#!/usr/bin/env python3
"""Strict real X11 window screenshot and mouse E2E for Stun Desktop Editor.

Runs the desktop application in a visible window and drives it through X11.
Pixel evidence is captured from X11, never a simulated renderer. Requires
python3-xlib and Pillow on an actual X11 display (Xvfb supported).
Optional offline tesseract OCR; no remote service or HTTP provider.
"""
from __future__ import annotations

import argparse
import hashlib
from functools import lru_cache
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import time

WIDTH, HEIGHT = 928, 608
TITLE = "gUIkits Desktop Editor"
# Exercise root/client coordinate translation in the production application.
WINDOW_ORIGIN = (127, 83)
# Independent client-space contract: 24px shell padding, 680px toolbar content,
# 16px gap and a 136x36 Save control. Never derive the oracle from the
# runtime assets under test; a broken asset must not redefine correctness.
EXPECTED_SAVE_BOX = (720, 24, 856, 60)
SAVE_LAYOUT_TOLERANCE = 4
# Independent native-preview contract: the first 96x36 image in the 24px
# padded toolbar. Stay well inside its edges, not on caption/control pixels.
PREVIEW_ROI = (40, 32, 104, 52)
PREVIEW_CENTER = (72, 42)
PREVIEW_AWAY = (420, 72)
PREVIEW_WHITE = (255, 255, 255)
PREVIEW_GREEN = (0, 255, 0)
PREVIEW_RED = (255, 0, 0)
# Independent client contract: x=24+96+16=136, y=24. The 144x36
# black swatch has red [144,224), nested blue [192,272), y=[30,54).
# Interior ROIs distinguish source-over isolation from per-child opacity.
GROUP_ROIS = {
    "red": (156, 35, 180, 49),
    "overlap": (200, 35, 216, 49),
    "blue": (240, 35, 260, 49),
    "backing": (138, 35, 142, 49),
}
GROUP_CENTER = (208, 42)
# Independent third swatch contract: 24+96+16+144+16=296, y=24.
# Red [12,36)x[10,26), nested half-opacity blue [28,52)x[10,26),
# white physical impulse at (76,18), outer group opacity .75.
GAUSSIAN_BOX = (296, 24, 392, 60)
GAUSSIAN_CENTER = (328, 42)
GAUSSIAN_PROBES = {"red": (20,18), "overlap": (32,18), "blue": (44,18),
                   "left_halo": (11,18), "top_halo": (20,9),
                   "impulse": (76,18), "impulse_diagonal": (77,19),
                   "outside_support": (79,18), "backing": (4,4)}
# Fourth swatch: 392+16=408. Same independent source geometry, different
# radius/sigma contract; no runtime-asset-derived bounds or weights.
BLUR_BOX = (408, 24, 504, 60)
BLUR_CENTER = (440, 42)
BLUR_PROBES = dict(GAUSSIAN_PROBES, far_halo=(7,18),
                   impulse_far=(80,18), outside_wide_support=(85,18))


class VisualFailure(RuntimeError):
    def __init__(self, message, *, code="gui_failure"):
        super().__init__(message)
        self.code = code


class OcrMismatch(VisualFailure):
    """A readable frame has not reached the required visible state yet."""

    def __init__(self, message, words):
        super().__init__(message, code="ocr_mismatch")
        self.words = words


def is_button_blue(rgb):
    r, g, b = rgb[:3]
    # The business theme renders --color-primary as #1c4e80 (blue 128).
    # Allow four levels of rounding while requiring strong blue contrast.
    return (10 <= r <= 145 and 40 <= g <= 198 and
            b >= 124 and b >= g + 27 and b >= r + 72)


def detect_button(frame):
    """Find actual rendered CSS-blue Save surface (not a blind coordinate)."""
    get = frame.load()
    width, height = frame.size
    if width < 480 or height < 320:
        raise VisualFailure("GUI frame is unexpectedly small")
    n, xmin, ymin, xmax, ymax = 0, width, height, -1, -1
    for y in range(0, int(height * .35)):
        for x in range(int(width * .45), width - 8):
            if is_button_blue(get[x, y]):
                n += 1
                xmin, xmax = min(xmin, x), max(xmax, x)
                ymin, ymax = min(ymin, y), max(ymax, y)
    bw, bh = (xmax - xmin + 1, ymax - ymin + 1) if n else (0, 0)
    if not (n >= 400 and 70 <= bw <= 430 and 20 <= bh <= 88):
        raise VisualFailure(
            f"real Save button not visible: {n} blue pixels, {bw}x{bh} bbox")
    return xmin, ymin, xmax + 1, ymax + 1


def button_layout(box):
    """Compare rendered bounds with the fixed Linux editor layout contract."""
    if len(box) != 4 or not all(type(value) is int for value in box):
        raise VisualFailure("invalid rendered Save bounds", code="layout_mismatch")
    deltas = [actual - expected for actual, expected in zip(box, EXPECTED_SAVE_BOX)]
    return {
        "expected_box": list(EXPECTED_SAVE_BOX),
        "observed_box": list(box),
        "edge_deltas": deltas,
        "tolerance_pixels": SAVE_LAYOUT_TOLERANCE,
        "matches": all(abs(delta) <= SAVE_LAYOUT_TOLERANCE for delta in deltas),
    }


def count_changed(a, b, bounds, threshold=26):
    if a.size != b.size:
        raise VisualFailure("GUI frame geometry changed during screenshot")
    x1, y1, x2, y2 = bounds
    if not (0 <= x1 < x2 <= a.width and 0 <= y1 < y2 <= a.height):
        raise VisualFailure("invalid screenshot comparison area")
    first, second = a.load(), b.load()
    n = 0
    for y in range(y1, y2):
        for x in range(x1, x2):
            if max(abs(int(first[x, y][k]) - int(second[x, y][k]))
                   for k in range(3)) >= threshold:
                n += 1
    return n


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as file:
        while True:
            part = file.read(1024 * 1024)
            if not part:
                break
            h.update(part)
    return h.hexdigest()


def find_titled_windows(disp, title):
    from Xlib import X
    root = disp.screen().root
    stack, visited, matches = [(root, 0)], set(), []
    while stack:
        window, depth = stack.pop()
        if window.id in visited:
            continue
        visited.add(window.id)
        if len(visited) > 512:
            raise VisualFailure("too many X11 windows to identify unique GUI")
        try:
            name = window.get_wm_name()
            if isinstance(name, bytes):
                name = name.decode("utf-8", "replace")
            if name == title and window.get_attributes().map_state == X.IsViewable:
                matches.append(window)
            if depth < 5:
                stack.extend((child, depth + 1)
                             for child in window.query_tree().children)
        except Exception:
            continue  # Other processes may close windows during traversal.
    return matches


def window_rect(disp, window):
    root = disp.screen().root
    geometry = window.get_geometry()
    # python-xlib's receiver is the destination, its argument the source:
    # Window.translate_coords(self, src_window, src_x, src_y).
    pos = root.translate_coords(window, 0, 0)
    if not pos.same_screen:
        raise VisualFailure("native window is on a different X11 screen")
    return int(pos.x), int(pos.y), int(geometry.width), int(geometry.height)


def place_window(disp, window, report, *, deadline):
    """Send one move request and require the actual client origin to settle."""
    initial = window_rect(disp, window)
    screen = disp.screen().root.get_geometry()
    report.update(initial_rect=list(initial), requested_origin=list(WINDOW_ORIGIN),
                  observed_rect=list(initial),
                  screen_size=[int(screen.width), int(screen.height)])
    x, y = WINDOW_ORIGIN
    if not (x > 0 and y > 0 and x + initial[2] <= screen.width and
            y + initial[3] <= screen.height):
        raise VisualFailure("off-origin GUI does not fit its X11 screen",
                            code="window_placement_failed")
    geometry = window.get_geometry()
    errors = []

    def move_error(error, _request):
        errors.append(str(error))
        return True

    # Configure uses parent-relative outer coordinates; translate only by the
    # required root-space delta, retaining parent offsets and window borders.
    window.configure(x=int(geometry.x) + x - initial[0],
                     y=int(geometry.y) + y - initial[1], onerror=move_error)
    disp.sync()
    if errors:
        raise VisualFailure("X11 rejected the window move: " + errors[0],
                            code="window_placement_failed")
    settle_deadline = min(deadline, time.monotonic() + 2.0)
    while time.monotonic() < settle_deadline:
        observed = window_rect(disp, window)
        report["observed_rect"] = list(observed)
        if observed[2:] != initial[2:]:
            raise VisualFailure("moving the GUI changed its client size",
                                code="window_placement_failed")
        if observed[:2] == WINDOW_ORIGIN:
            return observed
        time.sleep(.05)
    raise VisualFailure(
        f"native GUI did not reach screen origin {list(WINDOW_ORIGIN)}: "
        f"observed {report['observed_rect']}", code="window_placement_failed")


def capture(disp, window, *, expected_rect=None, desktop_path=None):
    from PIL import ImageGrab
    rect = window_rect(disp, window)
    if expected_rect is not None and rect != tuple(expected_rect):
        raise VisualFailure("native GUI moved or resized before capture",
                            code="window_geometry_changed")
    x, y, w, h = rect
    screen = ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).convert("RGB")
    if window_rect(disp, window) != rect:
        raise VisualFailure("native GUI moved or resized during capture",
                            code="window_geometry_changed")
    if x < 0 or y < 0 or x + w > screen.width or y + h > screen.height:
        raise VisualFailure("the real GUI is not fully visible on its X11 screen")
    if desktop_path is not None:
        screen.save(desktop_path)
    return screen.crop((x, y, x + w, y + h))


def mouse(disp, window, x, y, *, click=False, expected_rect=None):
    from Xlib import X
    from Xlib.ext import xtest
    rect = window_rect(disp, window)
    if expected_rect is not None and rect != tuple(expected_rect):
        raise VisualFailure("native GUI moved or resized before mouse input",
                            code="window_geometry_changed")
    ox, oy, w, h = rect
    if not (0 <= x < w and 0 <= y < h):
        raise VisualFailure("mouse target was outside real window")
    disp.set_input_focus(window, X.RevertToParent, X.CurrentTime)
    xtest.fake_input(disp, X.MotionNotify, x=ox + x, y=oy + y)
    disp.sync()
    pointer = window.query_pointer()
    observed_screen = [int(pointer.root_x), int(pointer.root_y)]
    observed_client = [int(pointer.win_x), int(pointer.win_y)]
    if (not pointer.same_screen or pointer.root.id != disp.screen().root.id or
            observed_screen != [ox + x, oy + y] or observed_client != [x, y] or
            window_rect(disp, window) != rect):
        raise VisualFailure("XTest pointer did not reach the real client target",
                            code="mouse_target_mismatch")
    if click:
        xtest.fake_input(disp, X.ButtonPress, 1)
        disp.sync()
        time.sleep(.06)
        xtest.fake_input(disp, X.ButtonRelease, 1)
        disp.sync()
    return {"action": "left_click" if click else "move",
            "window_rect": list(rect), "client": [x, y],
            "screen": [ox + x, oy + y], "observed_screen": observed_screen,
            "observed_client": observed_client}


def request_close(disp, window):
    from Xlib import X, protocol
    protocols = disp.intern_atom("WM_PROTOCOLS")
    delete = disp.intern_atom("WM_DELETE_WINDOW")
    accepts = window.get_wm_protocols()
    if accepts is None or delete not in accepts:
        raise VisualFailure("native window does not support WM_DELETE_WINDOW")
    message = protocol.event.ClientMessage(
        window=window, client_type=protocols,
        data=(32, [delete, X.CurrentTime, 0, 0, 0]))
    window.send_event(message, event_mask=0)
    disp.sync()


def label_starts_with(words, expected):
    """Match a confident leading word sequence without hiding uncertain words.

    Pure punctuation, including detected control borders, does not occupy a
    word position. Every meaningful observation does, even when its confidence
    is invalid or low: discarding an uncertain "Not" could turn failure into
    success. Only the required prefix needs to be readable; clipped trailing
    text does not invalidate an already established prefix.
    """
    if not isinstance(words, list) or not isinstance(expected, str):
        return False
    wanted = re.findall(r"\w+", expected.lower())
    if not wanted:
        return False
    tokens = []
    for word in words:
        if not isinstance(word, dict) or not isinstance(word.get("text"), str):
            return False
        try:
            confidence = float(word.get("confidence"))
        except (TypeError, ValueError):
            confidence = None
        for token in re.findall(r"\w+", word["text"].lower()):
            tokens.append((token, confidence))
    return len(tokens) >= len(wanted) and all(
        token == required and confidence is not None and
        math.isfinite(confidence) and 20 <= confidence <= 100
        for (token, confidence), required in zip(tokens, wanted))


def local_ocr(path, expected):
    """Optional offline OCR, supplemental to real pixel and input evidence."""
    result = subprocess.run(
        ["tesseract", str(path), "stdout", "--psm", "7", "tsv"],
        capture_output=True, text=True, timeout=15, check=False)
    if result.returncode:
        raise VisualFailure("local OCR failed: " + result.stderr[-320:])
    words = []
    for line in result.stdout.splitlines()[1:]:
        fields = line.split("\t", 11)
        if len(fields) != 12:
            continue
        try:
            conf = float(fields[10])
        except ValueError:
            conf = None
        if conf is not None and not math.isfinite(conf):
            conf = None  # Keep JSON valid and the unreadable word in position.
        if fields[11].strip():
            words.append({
                "text": fields[11].strip(), "confidence": conf,
                "box": [int(fields[i]) for i in (6, 7, 8, 9)]
            })
    found = re.findall(r"\w+", " ".join(x["text"] for x in words).lower())
    wanted = re.findall(r"\w+", expected.lower())
    if not label_starts_with(words, expected):
        raise OcrMismatch(
            f"visible OCR {found!r} did not start with confident words {wanted!r}", words)
    return words


def button_ocr(frame, box, path, expected):
    from PIL import Image, ImageOps
    # Exclude the control border while preserving antialiased glyph strokes.
    # Every label uses this same transform; full-window frames and the larger
    # hover/after pixel comparison region remain the visual/layout evidence.
    inner = (box[0] + 2, box[1] + 2, box[2] - 2, box[3] - 2)
    crop = frame.crop(inner)
    crop = ImageOps.invert(ImageOps.autocontrast(ImageOps.grayscale(crop)))
    crop = ImageOps.expand(
        crop.resize((crop.width * 3, crop.height * 3), Image.Resampling.BICUBIC),
        border=20, fill="white")
    crop.save(path)
    return local_ocr(path, expected)


def preview_rgb(frame):
    """Measure the whole interior swatch; a single lucky pixel is insufficient."""
    x1, y1, x2, y2 = PREVIEW_ROI
    if not (x2 <= frame.width and y2 <= frame.height):
        raise VisualFailure("native preview ROI outside real frame")
    pixels = frame.load()
    values = [pixels[x, y][:3] for y in range(y1, y2) for x in range(x1, x2)]
    rgb = tuple(round(sum(pixel[c] for pixel in values) / len(values)) for c in range(3))
    if any(max(abs(pixel[c] - rgb[c]) for c in range(3)) > 4 for pixel in values):
        raise VisualFailure("native preview swatch is not spatially uniform",
                            code="native_paint_pixels")
    return rgb


def group_rgb(frame):
    """Four independently measured interior areas of the actual window."""
    result = {}
    pixels = frame.load()
    for name, (x1, y1, x2, y2) in GROUP_ROIS.items():
        if not (0 <= x1 < x2 <= frame.width and 0 <= y1 < y2 <= frame.height):
            raise VisualFailure("group ROI outside real frame", code="group_opacity_pixels")
        values = [pixels[x, y][:3] for y in range(y1, y2) for x in range(x1, x2)]
        rgb = tuple(round(sum(pixel[c] for pixel in values) / len(values))
                    for c in range(3))
        if any(max(abs(pixel[c] - rgb[c]) for c in range(3)) > 4 for pixel in values):
            raise VisualFailure(f"group ROI {name} is not spatially uniform",
                                code="group_opacity_pixels")
        result[name] = rgb
    return result


def group_expected(opacity):
    # Red opaque, then a nested opaque blue group at .5. On black backing
    # the outer group contributes o*red, o*(.5 red + .5 blue), o*.5 blue.
    return {"red": (round(255 * opacity), 0, 0),
            "overlap": (round(127.5 * opacity), 0, round(127.5 * opacity)),
            "blue": (0, 0, round(127.5 * opacity)),
            "backing": (0, 0, 0)}


def group_matches(samples, opacity, tolerance=4):
    expected = group_expected(opacity)
    return samples.keys() == expected.keys() and all(
        preview_matches(samples[name], rgb, tolerance) for name, rgb in expected.items())


def group_fraction(samples, start, end):
    # Every ROI must describe the same sampled group opacity. This rules out
    # independently faded children and a changed background or nested clip.
    if start == end:
        return None
    opacity = samples["red"][0] / 255.0
    fraction = (opacity - start) / (end - start)
    if not 0.12 <= fraction <= 0.88:
        return None
    return fraction if group_matches(samples, opacity, 5) else None


def preview_matches(rgb, expected, tolerance=4):
    return all(abs(a - b) <= tolerance for a, b in zip(rgb, expected))


def preview_fraction(rgb, start, end):
    """Require a genuine interior sample of the specified RGB interpolation."""
    axis = max(range(3), key=lambda c: abs(end[c] - start[c]))
    span = end[axis] - start[axis]
    if span == 0:
        return None
    fraction = (rgb[axis] - start[axis]) / span
    if not 0.12 <= fraction <= 0.88:
        return None
    expected = tuple(start[c] + (end[c] - start[c]) * fraction for c in range(3))
    return fraction if preview_matches(rgb, expected, 7) else None


def qualify_native_preview(disp, target, process, expected_rect, deadline, out, report):
    """Visible XML hover and real Toad click through the actual editor host."""
    from PIL import Image
    report.update(roi=list(PREVIEW_ROI), samples=[], mouse_events=[])
    latest_desktop = out / "desktop_preview_latest.png"

    def retain(frame, name, rgb, elapsed, fraction=None):
        client_path = out / f"{name}.png"
        desktop_path = out / f"desktop_{name}.png"
        frame.save(client_path)
        latest_desktop.replace(desktop_path)
        x, y, w, h = expected_rect
        with Image.open(client_path) as client, Image.open(desktop_path) as desktop:
            if (client.mode != "RGB" or desktop.mode != "RGB" or
                    desktop.crop((x, y, x + w, y + h)).tobytes() != client.tobytes() or
                    preview_rgb(client) != rgb):
                raise VisualFailure("retained preview client pixels differ from root capture")
        sample = dict(frame=name, rgb=list(rgb), elapsed_seconds=round(elapsed, 4),
                      client=client_path.name, desktop=desktop_path.name)
        if fraction is not None:
            sample["fraction"] = round(fraction, 5)
        report["samples"].append(sample)

    def point(where, click=False):
        report["mouse_events"].append(mouse(
            disp, target, *where, click=click, expected_rect=expected_rect))

    def phase(name, endpoint, start=None, hold=.12):
        began = time.monotonic()
        phase_deadline = min(deadline, began + 3.5)
        last_fraction, intermediate_count = None, 0
        stable_since = None
        last_rgb = None
        while time.monotonic() < phase_deadline:
            if process.poll() is not None:
                raise VisualFailure(f"editor exited during native preview: {process.returncode}")
            frame = capture(disp, target, expected_rect=expected_rect,
                            desktop_path=latest_desktop)
            now = time.monotonic()
            rgb = preview_rgb(frame)
            last_rgb = rgb
            if start is not None:
                fraction = preview_fraction(rgb, start, endpoint)
                if fraction is not None and (last_fraction is None or
                                             fraction >= last_fraction + .10):
                    intermediate_count += 1
                    last_fraction = fraction
                    retain(frame, f"preview_{name}_{intermediate_count}",
                           rgb, now - began, fraction)
                    # The retained root capture is consumed; the next
                    # iteration captures fresh pixels before another record.
                    time.sleep(.025)
                    continue
            if preview_matches(rgb, endpoint):
                if stable_since is None:
                    stable_since = now
                elif now - stable_since >= hold:
                    if start is not None and intermediate_count < 2:
                        raise VisualFailure(
                            f"{name}: reached endpoint without two distinct intermediate frames",
                            code="native_paint_animation")
                    retain(frame, f"preview_{name}_final", rgb, now - began)
                    return
            else:
                stable_since = None
            time.sleep(.025)
        raise VisualFailure(f"{name}: expected {endpoint}, last RGB {last_rgb}",
                            code="native_paint_pixels")

    point(PREVIEW_AWAY)
    phase("initial", PREVIEW_WHITE)
    point(PREVIEW_CENTER)
    phase("hover_enter", PREVIEW_GREEN, PREVIEW_WHITE)
    point(PREVIEW_AWAY)
    phase("hover_exit", PREVIEW_WHITE, PREVIEW_GREEN)
    point(PREVIEW_CENTER)
    phase("hover_again", PREVIEW_GREEN, PREVIEW_WHITE)
    point(PREVIEW_CENTER, click=True)
    phase("toad_click", PREVIEW_RED, PREVIEW_GREEN)
    point(PREVIEW_AWAY)
    # A Toad override must survive removal of hover, beyond the 800ms
    # transition interval while the app receives native input.
    phase("toad_persist", PREVIEW_RED, hold=.95)
    report["result"] = "PASS"


def gaussian_expected(enabled, *, horizontal_only=False, radius=2, sigma=1.0):
    """Independent RGB oracle for the whole swatch, including quantization."""
    x1, y1, x2, y2 = GAUSSIAN_BOX
    width, height = x2 - x1, y2 - y1
    def quantize(value):
        return int(math.floor(value + .5))
    source = []
    for y in range(height):
        for x in range(width):
            red = 12 <= x < 36 and 10 <= y < 26
            blue = 28 <= x < 52 and 10 <= y < 26
            if (x, y) == (76, 18):
                source.append((255, 255, 255))
            elif blue:
                source.append((127 if red else 0, 0, 128))
            else:
                source.append((255, 0, 0) if red else (0, 0, 0))
    if enabled:
        support = range(-radius, radius + 1)
        kernel = [math.exp(-.5 * (i / sigma) ** 2) for i in support]
        total = sum(kernel)
        kernel = [v / total for v in kernel]
        for axis in (0, 1):
            if horizontal_only and axis == 1:
                break
            filtered = []
            for y in range(height):
                for x in range(width):
                    accum = [0., 0., 0.]
                    for k, weight in zip(support, kernel):
                        sx, sy = (x + k, y) if axis == 0 else (x, y + k)
                        if 0 <= sx < width and 0 <= sy < height:
                            pixel = source[sy * width + sx]
                            for c in range(3):
                                accum[c] += weight * pixel[c]
                    filtered.append(tuple(quantize(v) for v in accum))
            source = filtered
    # Black opaque backing is not a filter input. Multiply associated
    # color by the single outer group opacity after both passes.
    return tuple(tuple(quantize(.75 * c) for c in rgb) for rgb in source)


def blur_expected(radius, *, horizontal_only=False):
    # This editor is a 1x surface. Preserve unrounded logical sigma and ceil
    # the physical support independently of the runtime's implementation.
    return gaussian_expected(radius != 0, horizontal_only=horizontal_only,
                             radius=math.ceil(radius), sigma=max(.25, radius / 2))


# Rank a small, independent grid of possible intermediate kernels by edge
# and impulse probes. Require the ENTIRE swatch to match the chosen reference
# afterwards; a handful of plausible probe pixels never qualifies a frame.
BLUR_ANIMATION_PROBES = (
    tuple((x,18) for x in range(5,21)) +
    tuple((20,y) for y in range(2,17)) +
    tuple((x,18) for x in range(25,42)) +
    tuple((76+dx,18+dy) for dx,dy in ((0,0),(1,0),(0,1),(1,1),(2,0),(0,2),(3,0),(0,3)))
)


@lru_cache(maxsize=257)
def blur_animation_profiles(radius):
    """Separable analytic source profiles, independent of the shader weights.

    The swatch is a red/blue horizontal strip over rows [10,26), plus an
    isolated impulse at (76,18). The finite supports do not overlap.
    Quantize horizontal values before the vertical pass.
    """
    support = math.ceil(radius)
    sigma = max(.25, radius / 2)
    offsets = range(-support, support+1)
    raw = [math.exp(-.5*(k/sigma)**2) for k in offsets]
    total = sum(raw)
    weights = [v/total for v in raw]
    def q(v):
        return int(math.floor(v+.5))
    def weighted(x, lo, hi):
        return sum(w for k,w in zip(offsets,weights) if lo <= x+k < hi)
    columns = tuple(
        (q(255*weighted(x,12,28)+127*weighted(x,28,36)),
         q(128*weighted(x,28,52)), q(255*weighted(x,76,77)))
        for x in range(BLUR_BOX[2]-BLUR_BOX[0]))
    rows = tuple((weighted(y,10,26), weighted(y,18,19))
                 for y in range(BLUR_BOX[3]-BLUR_BOX[1]))
    return columns, rows


def blur_profile_pixel(profiles, x, y):
    columns, rows = profiles
    red, blue, impulse = columns[x]
    band, point = rows[y]
    def channel(v):
        return int(math.floor(.75*math.floor(v+.5)+.5))
    return (channel(red*band+impulse*point), channel(impulse*point),
            channel(blue*band+impulse*point))


def blur_animation_grid():
    # 1/32 logical pixel candidates, independent of frame timestamps or
    # application introspection. Profiles make the grid inexpensive.
    result = []
    for i in range(257):
        radius = i / 32
        profiles = blur_animation_profiles(radius)
        probes = tuple(blur_profile_pixel(profiles,x,y) for x,y in BLUR_ANIMATION_PROBES)
        result.append((radius, profiles, probes))
    return result


def estimate_blur_radius(pixels, start, end, grid):
    if start == end:
        return None
    width, height = BLUR_BOX[2]-BLUR_BOX[0], BLUR_BOX[3]-BLUR_BOX[1]
    # Very small nonzero kernels may be quantized to the same visible
    # result as identity. Never count a frame matching either endpoint.
    for endpoint in (start, end):
        profiles = blur_animation_profiles(endpoint)
        reference = tuple(blur_profile_pixel(profiles,x,y)
                          for y in range(height) for x in range(width))
        if gaussian_error(pixels, reference)["mismatched_pixels"] == 0:
            return None
    actual = tuple(pixels[y*width+x] for x,y in BLUR_ANIMATION_PROBES)
    ranked = []
    for radius, profiles, probes in grid:
        fraction = (radius-start)/(end-start)
        if not .14 <= fraction <= .86:
            continue
        deltas = [abs(a-b) for p,q in zip(actual,probes) for a,b in zip(p,q)]
        if max(deltas) <= 4:
            ranked.append((sum(deltas), radius, profiles))
    # Best probe candidates only; full-region reference is the same
    # tolerance as endpoints, no per-frame adjustment of the pixel budget.
    for _, radius, profiles in sorted(ranked, key=lambda x: (x[0],x[1]))[:8]:
        reference = tuple(blur_profile_pixel(profiles,x,y)
                          for y in range(height) for x in range(width))
        error = gaussian_error(pixels, reference)
        if error["mismatched_pixels"] == 0:
            return radius, error
    return None


def gaussian_pixels(frame, box=GAUSSIAN_BOX, *, code="gaussian5_pixels"):
    x1, y1, x2, y2 = box
    if not (0 <= x1 < x2 <= frame.width and 0 <= y1 < y2 <= frame.height):
        raise VisualFailure("Gaussian swatch outside real client frame", code=code)
    pixels = frame.load()
    return tuple(tuple(pixels[x,y][:3]) for y in range(y1,y2) for x in range(x1,x2))


def gaussian_error(actual, expected, tolerance=4):
    if len(actual) != len(expected) or not expected:
        raise VisualFailure("Gaussian swatch pixel extent mismatch", code="gaussian5_pixels")
    deltas = [max(abs(a-b) for a,b in zip(p,q)) for p,q in zip(actual,expected)]
    return {"max_delta": max(deltas), "mismatched_pixels": sum(d > tolerance for d in deltas),
            "total_pixels": len(deltas)}


def qualify_gaussian_swatch(disp, target, process, expected_rect, deadline, out, report,
                             *, box, probes, prefix, expected, steps, state_field,
                             error_code, companion=None, animation_grid=None):
    """Require exact real client/root pixels and discriminate every other state."""
    from PIL import Image
    latest = out / f"desktop_{prefix}_latest.png"
    report.update(box=list(box), probes={k:list(v) for k,v in probes.items()},
                  samples=[], mouse_events=[])
    width = box[2] - box[0]

    def retain(frame, name, state, pixels, error, other_errors, companion_error,
               elapsed, fraction=None):
        client_path = out / f"{prefix}_{name}.png"
        desktop_path = out / f"desktop_{prefix}_{name}.png"
        frame.save(client_path)
        latest.replace(desktop_path)
        x,y,w,h = expected_rect
        with Image.open(client_path) as client, Image.open(desktop_path) as desktop:
            if (client.mode != "RGB" or desktop.mode != "RGB" or
                    desktop.crop((x,y,x+w,y+h)).tobytes() != client.tobytes() or
                    gaussian_pixels(client, box, code=error_code) != pixels):
                raise VisualFailure("retained Gaussian pixels differ from desktop capture",
                                    code=error_code)
        sample = dict(frame=name, elapsed_seconds=round(elapsed,4),
                      pixels=error, opposite_mismatches=min(other_errors.values()),
                      rgb={key:list(pixels[py*width+px]) for key,(px,py) in probes.items()},
                      region_sha256=hashlib.sha256(bytes(c for rgb in pixels for c in rgb)).hexdigest(),
                      client=client_path.name, desktop=desktop_path.name)
        sample[state_field] = state
        if companion_error is not None:
            sample["fixed_gaussian5_pixels"] = companion_error
            sample["other_radius_mismatches"] = other_errors
        if fraction is not None:
            sample["estimated_radius"] = state
            sample["fraction"] = round(fraction,5)
            sample["radius_grid_step"] = 1/32
        report["samples"].append(sample)

    def phase(name, state, hold, start=None):
        began = time.monotonic()
        phase_deadline = min(deadline, began + 3.5)
        stable_since = None
        last_error = None
        last_fraction, intermediate_count = None, 0
        animated = animation_grid is not None and start is not None and start != state
        while time.monotonic() < phase_deadline:
            if process.poll() is not None:
                raise VisualFailure(f"editor exited during {prefix}: {process.returncode}")
            frame = capture(disp, target, expected_rect=expected_rect, desktop_path=latest)
            pixels = gaussian_pixels(frame, box, code=error_code)
            last_error = gaussian_error(pixels, expected[state])
            other_errors = {str(key): gaussian_error(pixels, value)["mismatched_pixels"]
                            for key,value in expected.items() if key != state}
            opposite = min(other_errors.values())
            companion_error = (gaussian_error(gaussian_pixels(frame), companion)
                               if companion is not None else None)
            now = time.monotonic()
            companion_ok = companion_error is None or companion_error["mismatched_pixels"] == 0
            if animated and companion_ok and last_error["mismatched_pixels"] > 0 and opposite > 0:
                # Not any of the four stationary states: a matched kernel must
                # lie strictly inside this particular transition and advance.
                estimated = estimate_blur_radius(pixels, start, state, animation_grid)
                if estimated is not None:
                    radius, error = estimated
                    fraction = (radius-start)/(state-start)
                    if last_fraction is None or fraction >= last_fraction + .12:
                        intermediate_count += 1
                        last_fraction = fraction
                        all_static_errors = dict(other_errors)
                        all_static_errors[str(state)] = last_error["mismatched_pixels"]
                        retain(frame, f"{name}_intermediate_{intermediate_count}", radius,
                               pixels, error, all_static_errors, companion_error,
                               now-began, fraction)
                        stable_since = None
                        time.sleep(.025)
                        continue
            if last_error["mismatched_pixels"] == 0 and opposite > 0 and companion_ok:
                if stable_since is None:
                    stable_since = now
                elif now - stable_since >= hold:
                    if animated and intermediate_count < 2:
                        raise VisualFailure(f"{name}: endpoint without two distinct intermediate kernels",
                                            code="group_blur_animation")
                    retain(frame, name, state, pixels, last_error, other_errors,
                           companion_error, now-began)
                    return
            else:
                stable_since = None
            time.sleep(.035)
        raise VisualFailure(f"{name}: {prefix} state={state}, last pixel errors {last_error}, "
                            f"intermediate kernels={intermediate_count}", code=error_code)

    previous = None
    for where, click, name, state, hold in steps:
        report["mouse_events"].append(mouse(
            disp, target, *where, click=click, expected_rect=expected_rect))
        phase(name, state, hold, previous)
        previous = state
    report["result"] = "PASS"


def qualify_native_gaussian(disp, target, process, expected_rect, deadline, out, report):
    """Real XML subtree, fixed H/V effect, routed Toad switch, persistent pixels."""
    steps = [
        (PREVIEW_AWAY, False, "initial_off", False, .15),
        (GAUSSIAN_CENTER, False, "hover_on", True, .15),
        (PREVIEW_AWAY, False, "hover_leave_off", False, .15),
        (GAUSSIAN_CENTER, False, "hover_again_on", True, .15),
        (GAUSSIAN_CENTER, True, "toad_off_while_hovered", False, .15),
        (PREVIEW_AWAY, False, "toad_off_persist", False, .5),
        (GAUSSIAN_CENTER, False, "toad_off_overrides_hover", False, .15),
        (GAUSSIAN_CENTER, True, "toad_on", True, .15),
        (PREVIEW_AWAY, False, "toad_on_persist", True, .8),
    ]
    qualify_gaussian_swatch(disp, target, process, expected_rect, deadline, out, report,
        box=GAUSSIAN_BOX, probes=GAUSSIAN_PROBES, prefix="gaussian",
        expected={False: gaussian_expected(False), True: gaussian_expected(True)},
        steps=steps, state_field="enabled", error_code="gaussian5_pixels")


def qualify_native_blur(disp, target, process, expected_rect, deadline, out, report):
    """Real variable-radius hover and routed Toad overrides; fixed filter stays on."""
    expected = {radius: blur_expected(radius) for radius in (0, 2, 4, 8)}
    steps = [
        (PREVIEW_AWAY, False, "initial_off", 0, .15),
        (BLUR_CENTER, False, "hover_four", 4, .15),
        (PREVIEW_AWAY, False, "hover_leave_off", 0, .15),
        (BLUR_CENTER, False, "hover_again_four", 4, .15),
        (BLUR_CENTER, True, "toad_eight", 8, .15),
        (PREVIEW_AWAY, False, "toad_eight_persist", 8, .5),
        (BLUR_CENTER, False, "toad_eight_overrides_hover", 8, .15),
        (BLUR_CENTER, True, "toad_two", 2, .15),
        (PREVIEW_AWAY, False, "toad_two_persist", 2, .8),
    ]
    qualify_gaussian_swatch(disp, target, process, expected_rect, deadline, out, report,
        box=BLUR_BOX, probes=BLUR_PROBES, prefix="blur", expected=expected,
        steps=steps, state_field="logical_radius", error_code="group_blur_pixels",
        companion=gaussian_expected(True), animation_grid=blur_animation_grid())


def qualify_native_group(disp, target, process, expected_rect, deadline, out, report):
    """Real nested subtree opacity, including hover transitions and Toad writes."""
    from PIL import Image
    report.update(rois={key: list(roi) for key, roi in GROUP_ROIS.items()},
                  samples=[], mouse_events=[])
    latest = out / "desktop_group_latest.png"

    def retain(frame, name, samples, elapsed, fraction=None):
        client_path = out / f"group_{name}.png"
        desktop_path = out / f"desktop_group_{name}.png"
        frame.save(client_path)
        latest.replace(desktop_path)
        x, y, w, h = expected_rect
        with Image.open(client_path) as client, Image.open(desktop_path) as desktop:
            if (client.mode != "RGB" or desktop.mode != "RGB" or
                    desktop.crop((x, y, x + w, y + h)).tobytes() != client.tobytes() or
                    group_rgb(client) != samples):
                raise VisualFailure("retained group pixels differ from desktop capture",
                                    code="group_opacity_pixels")
        sample = dict(frame=name, rgb={key: list(rgb) for key, rgb in samples.items()},
                      elapsed_seconds=round(elapsed, 4),
                      client=client_path.name, desktop=desktop_path.name)
        if fraction is not None:
            sample["fraction"] = round(fraction, 5)
        report["samples"].append(sample)

    def point(where, click=False):
        report["mouse_events"].append(mouse(
            disp, target, *where, click=click, expected_rect=expected_rect))

    def phase(name, endpoint, start=None, hold=.12):
        began = time.monotonic()
        phase_deadline = min(deadline, began + 3.5)
        previous_fraction, count = None, 0
        stable_since = None
        samples = None
        while time.monotonic() < phase_deadline:
            if process.poll() is not None:
                raise VisualFailure(f"editor exited during group preview: {process.returncode}")
            frame = capture(disp, target, expected_rect=expected_rect, desktop_path=latest)
            now = time.monotonic()
            samples = group_rgb(frame)
            if start is not None:
                fraction = group_fraction(samples, start, endpoint)
                if fraction is not None and (previous_fraction is None or
                                             fraction >= previous_fraction + .10):
                    count += 1
                    previous_fraction = fraction
                    retain(frame, f"{name}_{count}", samples, now - began, fraction)
                    time.sleep(.025)
                    continue
            if group_matches(samples, endpoint):
                if stable_since is None:
                    stable_since = now
                elif now - stable_since >= hold:
                    if start is not None and count < 2:
                        raise VisualFailure(f"{name}: fewer than two distinct group transition frames",
                                            code="group_opacity_animation")
                    retain(frame, f"{name}_final", samples, now - began)
                    return
            else:
                stable_since = None
            time.sleep(.025)
        raise VisualFailure(f"{name}: expected {group_expected(endpoint)}, last {samples}",
                            code="group_opacity_pixels")

    point(PREVIEW_AWAY)
    phase("initial", .5)
    point(GROUP_CENTER)
    phase("hover_enter", .75, .5)
    point(PREVIEW_AWAY)
    phase("hover_exit", .5, .75)
    point(GROUP_CENTER)
    phase("hover_again", .75, .5)
    point(GROUP_CENTER, click=True)
    phase("toad_click", .25, .75)
    point(PREVIEW_AWAY)
    phase("toad_persist", .25, hold=.95)
    # The second click must toggle the same routed group after hover has left.
    point(GROUP_CENTER, click=True)
    phase("toad_toggle", .75, .25)
    point(PREVIEW_AWAY)
    phase("toad_toggle_persist", .75, hold=.95)
    report["result"] = "PASS"


def run(args):
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    metadata = {
        "source_sha": args.source_sha, "binary": str(Path(args.exe).resolve()),
        "title": TITLE, "display": os.environ.get("DISPLAY", ""),
        "visible_window": False,
        "real_mouse_event": False, "result": "FAIL"
    }
    start = time.monotonic()
    disp, process, target = None, None, None
    close_requested = False
    try:
        try:
            from Xlib import display, X
            from PIL import ImageStat
        except ImportError as error:
            raise VisualFailure("python3-xlib and Pillow required for real GUI") from error
        if not os.environ.get("DISPLAY"):
            raise VisualFailure("real DISPLAY required; use xvfb-run or desktop X11")
        if not re.fullmatch("[0-9a-f]{40}", args.source_sha):
            raise VisualFailure("exact 40-character source HEAD required")
        if args.timeout <= 0 or args.minimum_changed < 1:
            raise VisualFailure("timeout and minimum changed pixels must be positive")
        exe = Path(args.exe).resolve(strict=True)
        if not exe.is_file() or not os.access(exe, os.X_OK):
            raise VisualFailure("native GUI executable missing or not executable")
        metadata["binary_sha256"] = sha256_file(exe)
        native_paint = getattr(args, "native_paint", False)
        backend = getattr(args, "backend", "opengl")
        if backend != "opengl" and not native_paint:
            raise VisualFailure("Vulkan selection requires native paint mode")
        command = [str(exe)]
        metadata["requested_backend"] = backend
        if native_paint:
            command.append("--native-paint-vulkan" if backend == "vulkan" else "--native-paint")
            names = ("editor_native_paint.xml", "editor.styles.json", "editor.toad", "preview.ppm")
            assets = exe.parent / "desktop_editor_assets"
            metadata["native_paint_assets_sha256"] = {
                name: sha256_file(assets / name) for name in names
            }
        disp = display.Display()
        prior = [w.id for w in find_titled_windows(disp, TITLE)]
        if prior:
            raise VisualFailure("existing same-title GUI makes window ownership ambiguous")
        with open(out / "application.log", "wb") as log:
            process = subprocess.Popen(
                command, cwd=str(exe.parent), stdout=log,
                stderr=subprocess.STDOUT, start_new_session=True)
            metadata["pid"] = process.pid
            deadline = time.monotonic() + args.timeout
            target = None
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise VisualFailure(
                        f"app exited before visible window: {process.returncode}")
                found = [w for w in find_titled_windows(disp, TITLE)
                         if w.id not in prior]
                if len(found) > 1:
                    raise VisualFailure("ambiguous multiple new application windows")
                if found:
                    target = found[0]
                    break
                time.sleep(.05)
            if target is None:
                raise VisualFailure("visible native window not created")
            x, y, width, height = window_rect(disp, target)
            if abs(width - WIDTH) > 8 or abs(height - HEIGHT) > 8:
                raise VisualFailure(f"wrong client geometry: {width}x{height}")
            pid = target.get_full_property(
                disp.intern_atom("_NET_WM_PID"), X.AnyPropertyType)
            if pid is not None and pid.value and int(pid.value[0]) != process.pid:
                raise VisualFailure("window PID belongs to another process")
            metadata.update(visible_window=True, window_id=hex(target.id),
                            window_rect=[x, y, width, height])
            metadata["window_placement"] = {}
            expected_rect = place_window(
                disp, target, metadata["window_placement"], deadline=deadline)
            metadata["window_rect"] = list(expected_rect)
            # GLFW maps the window before XML/controller initialization has
            # necessarily rendered. Wait for actual pixels, not a fixed sleep.
            ready_deadline = min(deadline, time.monotonic() + 6.0)
            ready, last_initial_error = False, "no frame captured"
            last_initial_code = "initial_state_not_reached"
            initial_samples, initial_stddev = 0, 0.0
            while time.monotonic() < ready_deadline:
                last_initial_code = "initial_state_not_reached"
                if process.poll() is not None:
                    raise VisualFailure(
                        f"app exited before rendered Save: {process.returncode}")
                before = capture(disp, target, expected_rect=expected_rect,
                                 desktop_path=out / "desktop_before.png")
                before.save(out / "before.png")
                initial_samples += 1
                variation = max(ImageStat.Stat(before).stddev)
                initial_stddev = max(initial_stddev, variation)
                metadata["initial_frame_samples"] = initial_samples
                metadata["initial_max_stddev"] = round(initial_stddev, 4)
                try:
                    if variation < 8:
                        raise VisualFailure("real GUI screenshot is blank")
                    box = detect_button(before)
                except VisualFailure as exc:
                    last_initial_error = str(exc)
                    time.sleep(.08)
                    continue
                roi = (max(0, box[0] - 5), max(0, box[1] - 3),
                       min(width, box[2] + 5), min(height, box[3] + 3))
                metadata["save_button_box"] = list(box)
                metadata["save_button_layout"] = button_layout(box)
                if args.ocr_initial:
                    try:
                        metadata["initial_ocr"] = button_ocr(
                            before, box, out / "before_button_ocr.png",
                            args.ocr_initial)
                        metadata["initial_ocr_observed"] = metadata["initial_ocr"]
                    except OcrMismatch as exc:
                        last_initial_error = str(exc)
                        metadata["initial_ocr_last_mismatch"] = str(exc)
                        metadata["initial_ocr_observed"] = exc.words
                        time.sleep(.08)
                        continue
                if not metadata["save_button_layout"]["matches"]:
                    last_initial_code = "layout_mismatch"
                    last_initial_error = (
                        f"rendered Save bounds {list(box)} differ from required "
                        f"{list(EXPECTED_SAVE_BOX)} beyond {SAVE_LAYOUT_TOLERANCE}px")
                    time.sleep(.08)
                    continue
                ready = True
                break
            if not ready:
                raise VisualFailure(
                    "initial GUI state not reached: " + last_initial_error,
                    code=last_initial_code)
            if native_paint:
                metadata["native_paint"] = {"result": "FAIL"}
                qualify_native_preview(disp, target, process, expected_rect,
                                       deadline, out, metadata["native_paint"])
                print("NATIVE_PAINT PASS", args.source_sha,
                      "real hover, interpolation, Toad click and persistence")
                metadata["native_group_opacity"] = {"result": "FAIL"}
                qualify_native_group(disp, target, process, expected_rect,
                                     deadline, out, metadata["native_group_opacity"])
                print("NATIVE_GROUP_OPACITY PASS", args.source_sha, backend,
                      "nested overlap, group interpolation, routed Toad click and persistence")
                metadata["native_gaussian5"] = {"result": "FAIL"}
                qualify_native_gaussian(disp, target, process, expected_rect,
                                        deadline, out, metadata["native_gaussian5"])
                print("NATIVE_GAUSSIAN5 PASS", args.source_sha, backend,
                      "whole swatch H/V oracle, real hover and routed Toad persistence")
                metadata["native_group_blur"] = {"result": "FAIL"}
                qualify_native_blur(disp, target, process, expected_rect,
                                    deadline, out, metadata["native_group_blur"])
                print("NATIVE_GROUP_BLUR PASS", args.source_sha, backend,
                      "four radius states, continuous intermediate kernels, whole swatch H/V oracle, fixed companion and routed Toad persistence")
            center = ((box[0] + box[2]) // 2, (box[1] + box[3]) // 2)
            metadata["hover_mouse"] = mouse(
                disp, target, *center, expected_rect=expected_rect)
            time.sleep(.20)
            hovered = capture(disp, target, expected_rect=expected_rect,
                              desktop_path=out / "desktop_hover.png")
            hovered.save(out / "hover.png")
            metadata["save_click"] = mouse(
                disp, target, *center, click=True, expected_rect=expected_rect)
            metadata["real_mouse_event"] = True
            post, matched_since, matching_frames = None, None, 0
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise VisualFailure(
                        f"app exited before Save completed: {process.returncode}")
                frame = capture(disp, target, expected_rect=expected_rect,
                                desktop_path=out / "desktop_after.png")
                # Keep the latest frame even on a timeout or failed Save.
                frame.save(out / "after.png")
                changed = count_changed(hovered, frame, roi)
                metadata["changed_button_pixels"] = changed
                matched = changed >= args.minimum_changed
                if matched and args.ocr_after:
                    try:
                        metadata["after_ocr"] = button_ocr(
                            frame, box, out / "after_button_ocr.png", args.ocr_after)
                        metadata["after_ocr_observed"] = metadata["after_ocr"]
                    except OcrMismatch as exc:
                        metadata["after_ocr_last_mismatch"] = str(exc)
                        metadata["after_ocr_observed"] = exc.words
                        matched = False
                if matched:
                    matching_frames += 1
                    if matched_since is None:
                        matched_since = time.monotonic()
                    if matching_frames >= 2 and time.monotonic() - matched_since >= .22:
                        post = frame
                        break
                else:
                    matched_since, matching_frames = None, 0
                time.sleep(.08)
            if post is None:
                if args.ocr_after:
                    raise VisualFailure(
                        "real Save click did not reach stable visible completion: " +
                        metadata.get("after_ocr_last_mismatch", "no qualifying pixel change"),
                        code="completion_not_reached")
                raise VisualFailure(
                    "real Save click did not change visible button beyond hover",
                    code="completion_not_reached")
            post.save(out / "after.png")
            close_requested = True
            request_close(disp, target)
            try:
                code = process.wait(timeout=5)
            except subprocess.TimeoutExpired as exc:
                raise VisualFailure("GUI ignored real WM_DELETE_WINDOW") from exc
            if code != 0:
                raise VisualFailure(f"native GUI exited with code {code}")
            metadata.update(result="PASS", exit_code=code,
                            duration_seconds=round(time.monotonic() - start, 2))
    except BaseException as exc:
        metadata["error"] = str(exc)
        metadata["failure_code"] = getattr(exc, "code", type(exc).__name__)
        metadata["application_alive_on_failure"] = (
            process is not None and process.poll() is None)
        raise
    finally:
        try:
            # A visible mismatch still owns a live native application. Ask it to
            # close normally before any bounded forced cleanup; keep the original
            # visual failure and report cleanup separately for negative scenarios.
            if (process is not None and process.poll() is None and target is not None
                    and disp is not None and not close_requested):
                try:
                    request_close(disp, target)
                    process.wait(timeout=5)
                    metadata["cleanup_mode"] = "wm_delete_window"
                except Exception as exc:
                    metadata["cleanup_mode"] = "wm_delete_window_failed"
                    metadata["cleanup_error"] = str(exc)
            if process is not None and process.poll() is None:
                metadata["cleanup_mode"] = "terminate"
                process.terminate()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    metadata["cleanup_mode"] = "kill"
                    process.kill()
                    try:
                        process.wait(timeout=2)
                    except subprocess.TimeoutExpired:
                        metadata["cleanup_error"] = "native process did not exit after SIGKILL"
            if process is not None:
                metadata.setdefault("cleanup_mode",
                                    "wm_delete_window" if close_requested else "already_exited")
                metadata["cleanup_exit_code"] = process.poll()
        except Exception as exc:
            metadata["cleanup_error"] = str(exc)
        if disp is not None:
            try:
                disp.close()
            except Exception as exc:
                metadata["display_cleanup_error"] = str(exc)
                metadata.setdefault("cleanup_error", "X11 display close failed: " + str(exc))
        cleanup_failed = metadata["result"] == "PASS" and "cleanup_error" in metadata
        if cleanup_failed:
            metadata.update(result="FAIL", failure_code="cleanup_failed",
                            error="native GUI cleanup failed: " + metadata["cleanup_error"])
        metadata["duration_seconds"] = round(time.monotonic() - start, 2)
        (out / "evidence.json").write_text(
            json.dumps(metadata, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        if cleanup_failed:
            raise VisualFailure(metadata["error"], code="cleanup_failed")
    print("GUI E2E PASS", metadata["source_sha"],
          "changed_pixels", metadata["changed_button_pixels"])
    return metadata


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--source-sha")
    parser.add_argument("--out", required=True)
    parser.add_argument("--timeout", type=float, default=12.0)
    parser.add_argument("--minimum-changed", type=int, default=38)
    parser.add_argument("--ocr-initial", default="")
    parser.add_argument("--ocr-after", default="")
    parser.add_argument("--native-paint", action="store_true",
                        help="qualify native image and isolated group previews")
    parser.add_argument("--backend", choices=("opengl", "vulkan"), default="opengl",
                        help="native-paint backend; no fallback")
    args = parser.parse_args(argv)
    try:
        if args.source_sha is None:
            args.source_sha = subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=Path(__file__).resolve().parents[2],
                text=True,
            ).strip()
        run(args)
        return 0
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        print("GUI E2E FAIL:", error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
