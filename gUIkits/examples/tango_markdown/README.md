# Streaming Markdown in Tango

Build Lucid with the Markdown and Markdown Inline grammar plugins. Set `LUCID_SOURCE_ROOT` to its source tree and `LUCID_BUILD_DIR` to its Slate build directory containing `lib` and `bin/ts`. Run `tango_markdown_demo` from an interactive terminal.

```sh
slate exec with-options -- run --preset native --features lucid-embed --target tango_markdown_demo
```

A worker sends the built-in document in timed chunks through the Tango mailbox.
The UI thread passes the complete UTF-8 suffix from each chunk to a read-only,
Tree-sitter-highlighted Lucid editor and a gUIkits Markdown preview. Both panes
follow the stream until you scroll back. Tango draws and presents both panes in
the terminal, with no assets to stage.

- **Tab** switches the active pane. Terminals narrower than 88 columns show one pane at a time.
- **Arrows** or **Page Up / Page Down** navigate the active pane.
- **Home** jumps to the beginning. **End** returns to the tail and resumes following.
- **Q** or **Esc** quits, including while the stream is active.
