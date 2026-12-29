# Chart gallery

The gallery renders all 17 gChart marks, representative Infographic layouts,
and all 15 Mermaid diagram types built by Slate. Mermaid examples cover block,
C4, class, entity-relationship, flowchart, Gantt, journey, Kanban, mind map,
quadrant, Sankey, sequence, state, timeline, and XY diagrams.

The DOT examples cover directed and undirected graphs, clusters, orthogonal
and polyline routing, all four rank directions, and all 14 node shapes
defined by the DOT parser.

Select a chart family and a sample, then use **View source** to inspect its
DSL. The sample catalog is in [catalog.cpp](catalog.cpp). Structure and bindings
live in [chart-gallery.html](chart-gallery.html); visual design lives in the
concrete [chart-gallery.css](chart-gallery.css), which imports Native Tailwind
and uses `@apply` alongside ordinary declarations and responsive media rules.

Click a mark in a gChart preview to highlight it and show the selected data
below the plot. The Toad click handler in [chart-gallery.toad](chart-gallery.toad) receives
the item ID, series, and value. Line, area, trail, and error band previews
support clicks at their data points.

In the Toad playground, switching chart types changes the group's
`data-motion-run` binding. The plot uses `motion="progress"` to sample the
320 ms reveal in [chart-gallery.css](chart-gallery.css). Candlesticks expand
from their opening price as the body and wicks appear. The caption shares
the same start time. Live appends and zoom commands leave the group running.

```powershell
slate run --preset windows-llvm-mingw --target guikits_chart_gallery
slate run --preset windows-llvm-mingw --target guikits_chart_gallery -- --list
slate run --preset windows-llvm-mingw --target guikits_chart_gallery -- flowchart
```

Use `--preset native` on Linux and macOS. Slate stages the gallery's XML,
CSS, Toad script, and image-marker assets beside the executable. The CSS is compiled into an
immutable typed style layer before the application is published.

The independent Slate test opens every sample in a hidden window and checks
mark selection through Toad, keyboard navigation, and the source view. It
checks Mermaid and DOT drawings at both desktop and compact widths.
