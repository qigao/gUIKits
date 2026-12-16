# Streaming Markdown in Tango

Set `NED_EMBED_SDK_ROOT` to the installed NED SDK prefix. Run `tango_markdown_demo` from an interactive terminal.

```sh
slate run --preset release-mingw-ned-embed --target tango_markdown_demo
```

A worker sends the built-in document in timed chunks through the Tango mailbox.
The UI thread passes the complete UTF-8 suffix from each chunk to a read-only,
Tree-sitter-highlighted NED editor and a gUIkits Markdown preview. Both panes
follow the stream until you scroll back. Tango draws and presents both panes in
the terminal, with no assets to stage.

- **Tab** switches the active pane. Terminals narrower than 88 columns show one pane at a time.
- **Arrows** or **Page Up / Page Down** navigate the active pane.
- **Home** jumps to the beginning. **End** returns to the tail and resumes following.
- **Q** or **Esc** quits, including while the stream is active.
