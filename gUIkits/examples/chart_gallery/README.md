# Chart gallery

The gallery renders all 17 gChart marks, representative Infographic layouts,
and all 15 Mermaid diagram types built by Slate. Mermaid examples cover block,
C4, class, entity-relationship, flowchart, Gantt, journey, Kanban, mind map,
quadrant, Sankey, sequence, state, timeline, and XY diagrams.

The DOT examples cover directed and undirected graphs, clusters, orthogonal
and polyline routing, all four rank directions, and all 14 node shapes
defined by the DOT parser.

Select a chart family and a sample, then use **View source** to inspect its
DSL. The sample catalog is in [catalog.cpp](catalog.cpp).

Click a mark in a gChart preview to highlight it and show the selected data
below the plot. The Toad click handler in [gallery.cpp](gallery.cpp) receives
the item ID, series, and value. Line, area, trail, and error band previews
support clicks at their data points.

```powershell
slate run --preset release-mingw --target guikits_chart_gallery
slate run --preset release-mingw --target guikits_chart_gallery -- --list
slate run --preset release-mingw --target guikits_chart_gallery -- flowchart
```

Use the `release` preset on Linux and macOS. Slate stages the gallery's HTML,
native styles, and image-marker assets beside the executable.

The independent Slate test opens every sample in a hidden window and checks
mark selection through Toad, keyboard navigation, and the source view. It
checks Mermaid and DOT drawings at both desktop and compact widths.
