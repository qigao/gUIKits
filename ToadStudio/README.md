# ToadStudio

The Windows preset uses the editor from a sibling `../ned` checkout. Its
current library is called `lucid_embed`. Build both projects with the same
LLVM-MinGW toolchain and vcpkg triplet. Run these commands from the
nanogui root after configuring both projects' SDKs.

```powershell
slate build --root ../ned --preset release-mingw --target lucid_embed
slate build --preset release-mingw-toadstudio --target guikits_toadstudio
slate test --preset release-mingw-toadstudio --filter test_guikits_toadstudio_smoke
& .\out\release-mingw-toadstudio\windows-x64\llvm-mingw-x64\bin\guikits_toadstudio.exe --project .\out\game-settings.json
```

The first launch with a new project path starts from the bundled Game Settings
template. Edits autosave to that path. Omitting `--project` reopens the default
workspace, which can contain an older project and its own widget palette.

Drag widgets from the left panel, double-click a caption to rename it, or
edit the selected widget in the inspector and press Enter.

- Drag the widget body or the handle above it onto blank space in the same
  container to move it. The outline previews its position. Release to commit
  or press Escape to cancel. Drag the bottom-right corner to resize.
- Drop on a sibling to reorder, or in the middle of a different container to
  reparent. These operations return the widget to the destination layout.
- In **Layout**, X and Y are pixel coordinates measured from the frame's
  content origin. W and H set the requested size. Moving stores a translation
  in `offsetX` and `offsetY` and keeps the original flex or grid slot, so
  siblings stay in place. **Reset position** removes the translation.

Use **P** to switch between widgets and the project outline, **/** for quick
insert, and **F9** for the native preview. **Split** and **Code** expose the
XML, generated declarations, and ToadScript controller. Ctrl+wheel zooms the
canvas, middle-drag pans, and Ctrl+0 resets the view.

## Containers and themes

Choose **Native**, **DaisyUI**, or **shadcn** above the widget search field.
Search and quick insert use the active catalog. A document can mix all three.
The themed controls use the local gUIkits CSS modules and native widgets.
They cover a subset of the web libraries and need no browser or JavaScript.

- Select a container and click a widget to insert it, or drag a widget onto
  the container. Use **Style** to change the layout, spacing and alignment.
- **Tabs** and **Accordion** start with two panels. Click a header to select
  its page or drop a widget on the header to place it inside that page.
  The canvas remembers the visible page while you edit another control.
  Edit the panel's `title` to rename it. Adding a panel to the parent
  creates another page.
- Select the parent in the outline and use **Widget → Set start** to choose
  which page opens in F9. The parent stores the page ID in `initialPage`.
  Changing pages on the canvas only affects the editor.
- **Splitter** starts with two panes. Drag the divider in F9 to resize them.
  Existing grid-based SplitView layouts keep their authored column spans.
- **Scroll area** has a fixed initial height. **Sidebar**, **Group box**,
  **Card**, **Panel**, **Row**, **Column** and **Grid** accept nested controls.
- **Collapsible** has an initial **Open** toggle. **Dialog** and **Drawer**
  show their contents inline for editing. In F9, use their trigger to open
  the overlay and **Close** or Escape to dismiss it.

Both themed catalogs include five **Blocks**. Setting row, Section header,
Sign-in form, Loading state and Action row insert groups of editable widgets.
One undo removes the entire insertion. The controls have no application logic
until you connect them to a controller.

To try the bundled **ControlCenter** example, launch a new project, press **P**
and choose **ControlCenter** under Windows & Viewports. It opens on Audio. Select
Accessibility, then Motion to edit a nested accordion. F9 opens on Audio
again. The Save changes and Cancel buttons are examples of button styling.
Existing saved workspaces keep their own documents.

Select a themed control to cycle its document theme in **Widget**. Buttons
also expose variant and size. Badges and alerts expose variant. ToadStudio
stores `daisyTheme` and `shadcnTheme` on the UI document, and `kit`, `variant`
and `size` on individual widgets. Undo and redo include those changes.

The canvas and F9 share the native XML and stylesheet generation. Canvas
selection and dragging stay in the editor. F9 runs controllers and interactive
controls. The original enterprise table and viewport demos retain their
simulated design view until a catalog container or themed control is added.

The existing `release-ned-embed` and `release-mingw-ned-embed` presets still
use the packaged NED SDK configured by `NED_EMBED_SDK_ROOT`.
