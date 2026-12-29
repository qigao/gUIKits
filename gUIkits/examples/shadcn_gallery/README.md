# shadcn/ui in gUIkits

The gallery uses native gUIkits widgets with XML, native Tailwind and Toad. Its light and
dark neutral palettes use semantic variables such as `--primary`, `--card`
and `--ring`. [shadcn/ui theming](https://ui.shadcn.com/docs/theming)

```powershell
slate run --preset windows-llvm-mingw --target shadcn_gallery
slate test --preset windows-llvm-mingw --target test_shadcn_gallery
```

Use `--preset native` on Linux and macOS. Slate stages the gallery assets
beside the executable.

The category bar and theme switch stay visible while the examples scroll.
Selecting a different category opens it at the top. Tab past the category
buttons to focus the examples, then use Page Up, Page Down, Home, or End.

## Use the styles in an application

Link `gUIkits_presets` for the shadcn theme layer. Load it first, then add
the application's concrete Tailwind CSS.

```cpp
#include <gUIkits/presets/shadcn.h>

builder.style_layer(gUIkits::shadcn_style_layer())
    .css_entry(css_source);
```

Opt in with `class="shadcn-ui"` on a container. Use `data-theme="dark"`, the
`dark` class, or the application's root theme mode to switch palettes. Pass
the concrete [shadcn-gallery.css](shadcn-gallery.css) file to override theme
tokens and styles within your own scope.

```xml
<main class="shadcn-ui">
  <section data-slot="card">
    <h2 data-slot="card-title">Project settings</h2>
    <label data-slot="label" for="project-name">Name</label>
    <input data-slot="input" id="project-name" aria-label="Name"/>
    <button data-slot="button" data-shadcn-variant="outline">Save</button>
  </section>
</main>
```

The gallery demonstrates buttons, badges, avatars, cards, separators, alerts,
progress, skeletons, tables, tabs, inputs, textareas, selects, checkboxes,
switches, radio groups, sliders, calendars, scroll areas, accordions, dialogs,
dropdown menus, tooltips, toasts, toggle groups, popovers, commands, data
tables, pagination, empty states, date pickers, fields, input groups, alert
dialogs, sheets, collapsibles, breadcrumbs, navigation menus, sidebars, button
groups, toggles, keyboard hints (Kbd), typography, input OTP, spinners, items,
charts, carousels, aspect ratios, code blocks, messages, bubbles, markers,
attachments, message scrollers, menubars, context menus, drawers, comboboxes,
native selects, direction, questionnaires, hover cards, resizable panels,
and traces. The gallery covers all 66 entries in the [shadcn/ui component catalog](https://ui.shadcn.com/docs/components).
The [gallery markup](shadcn-gallery.xml) shows the slots and ARIA attributes.

In Foundations, filter the release history by version, channel, or status.
Changing the filter or sort order returns to the first page. Clear filter
restores all releases and returns focus to the filter field.

The release metrics carousel switches between a bar chart of weekly downloads
and a line chart of build duration. Use Previous and Next or focus the chart
and press Left or Right. The chart frames keep a 4:3 ratio as the window resizes.
The adjacent code block copies both Windows commands with their line breaks.

In Typography, use the grouped buttons to change the preview size and
Monospace to switch typefaces. Focus the preview to resize it with Left and
Right Arrow or restore the default size with `0`.

The workspace example in Foundations links its Browse menu, sidebar, and
breadcrumb. Open Browse and use the arrow keys to move between destinations.
The sidebar can be hidden while keeping the current page open.

Release discussion shows a sample transcript with sender bubbles, a marker
for the release checks, and a text report you can preview inline. Focus the
transcript and use Home, End, or Page Up and Page Down to read it. Add update
reveals the next sample message. While you are reading older messages, the
transcript stays put and shows an unread count. Jump to latest clears that
count and resumes following new messages.

Release inspector shows a sample build trace. Select a step to read its
result and output. Drag the divider or focus it and use Left and Right on a
wide window or Up and Down on a compact window. Home and End set its size
limits. Hover over or focus Avery Chen to preview the build owner. Activate
the name to pin the preview and press Escape to dismiss it.

In Forms, enter a release date as `YYYY-MM-DD` or open Calendar. Tab into
the calendar, move by day or week with the arrow keys, and choose a date
with Enter or Space. Set date validates the field and updates the schedule.

Release verification in Forms accepts typed or pasted digits in one editable
field. Try sample code `246810` and press Enter or choose Verify code. The
status item shows the spinner while the demo checks the code, then reports
the result.

Release checklist in Forms uses a searchable platform combobox, an optional
set of checks, and an optional note. Use Up and Down to highlight a platform,
then press Enter or click a result. Previous and Review answers preserve your
answers. Skip clears the checks and moves to the note. The built-in gUIkits
select changes text direction and control order within the checklist.

The Overlays category shows how to compose a dialog from native buttons and
shadcn slots. The release review keeps keyboard focus inside the dialog while
it is open, restores focus to its trigger on dismissal, and uses a toast to
confirm the review.

After marking version 2.4 reviewed, use Clear review to open the alert
dialog and confirm the reset. The Release details sheet shows the current
project, release channel, schedule, and review status. Its release notes
can be expanded without closing the sheet.

In Release archive, use Left and Right to move between File and View, then
Down to open the menu. Right-click the archive, press Shift+F10 while it has
focus, or choose Actions to open its context menu. Preview manifest opens a
bottom drawer with the sample archive contents. Escape closes the drawer and
returns focus to the control that opened it.

Use Left and Right to move among the formatting toggles. Tab into Share options
to change its setting, then close it with Done or Escape. Search the Command
list by name and press Enter to run the first match, or use the arrow keys to
focus a result.

The Tailwind whitelist tests check the utility classes used by the gallery
and the cached registry summaries.

Place sibling `<radio>` widgets inside a container with `role="radiogroup"`
for exclusive selection. Give the group an accessible label.
