# gUIkits build queue in Tango

Run the example in an interactive terminal.

```sh
slate run --preset windows-llvm-mingw --target guikits_tango_demo
```

The dashboard simulates a build with prepare, compile, verify, and package
jobs. Debug and Release use different compile workloads. The worker slider
changes how quickly jobs advance, and the verification checkbox can skip the
verify job. Each job has a horizontal progress bar. A sparkline plots the last
12 or 24 updates on a fixed 0–100% scale, alongside overall progress and recent
activity.
**Start build** becomes **Pause**, **Resume**, or **Run again** as the queue
changes state. **Reset** clears progress and keeps your settings.

- Click to choose a profile, toggle verification or start a build. Drag the worker slider and use the wheel to scroll.
- In Lucid, hold **Shift** when starting a drag to select terminal text. **Ctrl+Shift+C** copies it.
- **Tab** moves between controls.
- On the profile, **Up/Down** select a value. **Enter** opens or accepts the menu.
- On the history selector, **Up/Down** switch between 12 and 24 updates.
- **Left/Right** change the worker count. **Space** toggles verification.
- **Enter** or **Space** activates a button.
- **Page Up/Down** scroll the dashboard when the panes stack in a narrow terminal.
- **Q** quits. **Esc** closes an open menu or quits the dashboard.

`application.cpp` mounts the XML and native Tailwind styles with the gUIkits widget registry.
Theme variables set the chart colors, and a Toad handler applies the history selector's
range. `progress_history.cpp` paints the sparkline using terminal glyphs.
`main.cpp` bridges Tango keyboard and mouse events and posts timed ticks through the Tango
mailbox. The UI thread owns the model and ignores ticks from previous runs.
