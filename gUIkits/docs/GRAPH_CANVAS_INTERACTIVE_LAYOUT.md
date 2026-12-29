# Interactive GraphCanvas and gLayout

> **Status:** The linked `<graph>` widget implements manual editing, incremental routing,
> nested groups, explicit layered layout of root nodes and groups, and fit to view.
> **Tracking:** [GraphCanvas #378](https://github.com/qigao/gUIKits/issues/378) (end-to-end);
> [gLayout #161](https://github.com/qigao/gUIKits/issues/161) (algorithms only);
> [gUIkits native Widget #375](https://github.com/qigao/gUIKits/issues/375) (host/SDK/plugin ABI).
> Linked native Widget work is tracked in [#376](https://github.com/qigao/gUIKits/pull/376).
> Downstream SDK validation is tracked in [#31](https://github.com/qigao/gUIKits/issues/31).

## 1. Problem / decisions

A DOT/Mermaid renderer computes a static diagram. A Node Editor must preserve a
user's *document*, intent, graph geometry, current tool and undo history while
nodes, ports, edges and groups change interactively. Recomputing the entire
layout on every pointer movement destroys manually assigned positions and
frequently breaks visual continuity.

**Decisions:**

1. Keep the existing **one** `glayout` C++17 algorithm kernel. It
   knows only graphs, geometry, constraints and routes. No UI, gUIkits, ImGui,
   gCanvas, Qt, scripting, PluginHost or duplicate engine dependencies.
2. Use gUIkits's existing **Box / Element / WidgetRegistry / EventDispatcher /
   RenderCommandList** and, once qualified, its linked `NativeCanvasWidget`
   adapter. No independent event, styling or drawing tree.
3. Keep graph document, typed ports, selection, edit history and user layout
   outside the Box in an application-owned GraphEdit model. The Box contains
   the corresponding UI semantic Elements; this is not a second UI tree.
4. Manual editing is the default. Assisted/local rearrangement and full
   automatic layout are **explicit commands**, not implicit side effects.
5. Treat a drag as reversible preview plus one atomic document transaction.
   Route failures are typed failures, **not** a straight-line fallback.
6. Match resource bounds and upstream semantics exactly: neither the C++17
   algorithms nor their current input size limits imply large interactive
   editor readiness. No automatic routing "best effort" on failure.

## 2. Current actual reusable code

| Source and target | Accepted capability | Important boundary |
| --- | --- | --- |
| `glayout/graph.h` — gLayout core | stable node string ID and caller-order `Graph` / `Layout` | `Edge` is indexed by node position, has **no persistent edge ID, socket ID or editing history** |
| `layered.h` — `glayout::layout_layered` | deterministic SCC / layered placement | stateless whole-graph layout, `Options::max_nodes=4096` |
| `projection.h`, `vpsc.h` — `glayout::project_graph`, `glayout::solve_vpsc` | exact hard pins; alignments; separations; collision avoidance; bounded verification | batch solver, no persistent edit-session cache |
| `orthogonal.h`, `polyline.h` — `glayout::route_orthogonal`, `glayout::route_polyline` | rectangle-obstacle paths and validated exact terminal anchors, no hidden fallback | default `max_nodes=256`, `max_routes=1024`; routed edges are returned in request order |
| `port_bindings.h` — `glayout::bind_named_ports` | measured named ports → exact boundary side and fractional offset | rejects synthetic/interior/unmeasured sockets |
| `nudging.h` / `polyline_nudging.h` | bounded multi-edge local crossing/overlap improvement | not globally crossing-optimal or generally incremental |
| `topology.h`, `topology_edits.h` | conservative signed crossing audit, optional explicit bend edits | not a universal drag gate: self-loops, ambiguous/shared paths and compound obstacles are not universally supported |
| `charts/dotgraph/src/layout/dotgraph_layout.cpp`, `charts/dotgraph/src/ui/guikits_dotgraph_snapshot.cpp` | parsed DOT → gLayout → immutable Box-owned visual snapshot | not a mutable editor; do **not** mutate/render the parser AST as editor state |

NanoGUI consumes gLayout from the published Slate SDK. [gView v0.0.18](https://github.com/qigao/gView/releases/tag/v0.0.18)
Algorithm work remains tracked by #161.
No forced `gLayout` monolith or solver/provider selector.

## 3. Ownership and data flow

```text
Application document (the only authoritative graph/document state)
   GraphEditSnapshot + typed commands + Undo/Redo journal
     | immutable input revision and stable IDs
     v
GraphEdit adapter/controller (UI-neutral data/geometry bridge, NOT a solver)
   stable IDs -> GraphCore node indices and RouteRequest ordering
   edit delta -> affected nodes/obstacles/routes; route cache/validation
     | explicitly selects existing bounded algorithm
     v
gLayout (Layered / Projection / VPSC / Routing / Topology, as needed)
     | validated geometry tagged with input revision
     v
GraphCanvas (gUIkits Widget, Box-owned semantic parts, viewport transform)
   one EventDispatcher / pointer capture / focus / RenderCommandList
     | host's existing backend
     v
gUIkits renderer -> gCanvas / native backend
```

**No second graph execution runtime:** business compute graphs, Orbit actors and
TurboMedia processing graphs are not this document's graph geometry model.
The GraphEdit adapter should initially live alongside the real Charts/gUIkits
graph editor integration, **not** inside the renderer-independent algorithm
targets. Move only proven reusable pure geometry work into upstream gLayout.

### 3.1 Proposed contracts (pseudocode — NOT installed headers or ABI)

```cpp
using NodeId = std::string;  // canonical, validated and unique per document
using EdgeId = std::string;  // stable across reorder/insert/delete
using PortId = std::string;  // unique within the owning node
using Revision = std::uint64_t;

enum class EditMode { Manual, Assisted, Auto };
enum class EditOp { MoveNodes, ResizeNode, ConnectPorts, DeleteEdge,
                    ChangePort, ChangeGroup, CollapseGroup, ApplyAutoLayout };

struct GraphEditSnapshot {
    Revision document_revision;
    Revision geometry_revision;
    std::vector<EditorNode> nodes; // IDs, dimensions, user world positions
    std::vector<EditorPort> ports; // measured local anchors and explicit side
    std::vector<EditorEdge> edges; // EdgeId + NodeId + PortId endpoint pair
    std::vector<EditorGroup> groups;
    std::vector<CommittedRoute> routes; // keyed by EdgeId
};

struct GraphEditDelta {
    Revision expected_document_revision;
    EditOp operation;
    std::vector<NodeId> changed_nodes;
    std::vector<PortId> changed_ports; // owning node identity also required
    std::vector<EdgeId> changed_edges;
    std::vector<WorldRect> old_and_new_obstacle_bounds;
};

struct GeometryCandidate {
    Revision input_document_revision;
    Revision input_geometry_revision;
    std::uint64_t mount_generation;
    std::vector<NodePlacement> changed_positions;
    std::vector<EdgeRoute> changed_routes;
    DirtySet affected; // stable IDs; no pointer to Box/Widget/Element
    GeometryStatus status; // capacity/no path/invalid ports/etc.
};
```

These are conceptual **application adapter** types; they do not change
`GraphCore::Edge` or the current `RouteRequest` C++ ABI. The adapter
constructs a stable ID→index table for each immutable input snapshot and
carries an `EdgeId`→route-request-index table back into the result. Sorting
and all tie breaks use stable IDs, **not** unordered container iteration.
A duplicate/renamed ID must fail or be an explicit document command.

The document revision changes on every committed document mutation. Geometry
revision changes on committed route/placement changes; viewport pan/zoom is
an independent view revision. The mounted widget has a separate generation
to reject callbacks and async completions from retired/replaced Box scopes.
Never store raw `Element*`, `Widget*` or graphics pointers in worker input
or in the document.

## 4. Interaction and view policy

**Manual.** Drag individual nodes or groups, connect measured ports, and
use Shift-click or a marquee to select nodes. Clicking a visible route selects
its logical EdgeId. Delete or Backspace removes that link or the selected nodes.
Batch node deletion removes dependent ports, links, and proxy bindings in one
transaction. A locked or unknown node rejects the entire deletion.

**Auto layout.** The focused canvas handles `L`. The desktop example also
provides an Auto layout button. `GraphEditDocument::auto_layout` feeds measured
root-node and group bounds and their dependencies into `layout_layered`, using
left-to-right placement by default. The C++ caller can select the direction.
Each top-level group moves as a unit with its nested frames and member nodes.
Its placement bounds include hidden descendants so they have room when the
group expands. `project_graph` pins the containing unit of each locked node
at its original world coordinates. The document validates measured ports and
routes after placement and commits one undo entry if positions changed.

**Fit.** `F` frames visible node rectangles, expanded group outlines and
route points in the viewport. It changes only that canvas's pan and zoom.
The supported range is 10% to 300%, so very large documents may require panning.

**Arrange selection.** Select nodes by Shift-click, marquee, or `Ctrl+A` on the
canvas. Choose an alignment or distribution from the desktop toolbar. Alignment
uses the selection's bounds or a selected locked node as its reference.
Distribution keeps the first and last nodes fixed and equalizes the gaps between
their edges, accounting for different node sizes. Each command changes only
the chosen axis of selected, unlocked nodes. A conflicting lock, overlap or
route failure leaves geometry and history intact. The canvas draws a guide for
the current arrangement, and Undo restores the previous geometry and routes.

| Shortcut | Selection command |
| --- | --- |
| `Ctrl+Shift` + arrow | Align to that edge |
| `Ctrl+Shift+H` or `Ctrl+Shift+V` | Align centers on the horizontal or vertical axis |
| `Ctrl+Alt+H` or `Ctrl+Alt+V` | Distribute horizontally or vertically |

**Creation.** The desktop example's Add node button passes a node and its
measured input and output ports to `GraphEditDocument::add_node`. The host
defines the node's template and ID. Layout and topology use the same undo stack.

### Components for further layout and editing commands

| Component | Ownership and behavior | Acceptance |
| --- | --- | --- |
| Layout inside groups | The placement adapter arranges a selected group's direct children, measures its new bounds and applies the accepted parent-local positions. Expanded and collapsed groups retain their port bindings and use measured boundary coordinates. | Nested groups retain IDs and membership. Locks and crossing routes remain valid through Undo and Redo. |
| Node palette | The host provides searchable templates and creates a selected template at the pointer's world position. A create-and-connect command validates the ports and publishes both edits together. | Escape restores focus to the canvas. An invalid port or placement leaves the graph unchanged. |
| Node content slots | The Box owns and measures the node's gUIkits children. The document stores measured rectangles and port anchors. Input controls receive focus and pointer events through EventDispatcher. | Typing into a focused control leaves graph shortcuts inactive. Resizing a node updates its measured anchors and validates affected routes in one transaction. |

### 4.1 Gesture and transaction

```text
Idle -> PointerDown -> (threshold) DragPreview -> Commit
             |                    |               |
             +--click/selection   +--Escape-------+--> Cancel
                                  +--focus loss---+--> Cancel
                                  +--unmount------+--> Cancel
```

One host EventDispatcher owns input/capture; ToolManager state determines
whether the **captured interaction**, an exact hit-tested handle, the active
tool, or canvas navigation receives the event. Input handling cannot
independently create a second capture mechanism. Only the UI owner thread
may commit the application's document; render callbacks never mutate it.

Gesture previews are transient and may show a rubber-band or temporary
unvalidated connector, **clearly marked as preview**. They must never be
reported as validated committed routes. At MouseUp, prepare candidate node
positions and routes, validate geometry, and publish the complete document
transaction; otherwise restore the prior committed geometry, clear capture
and show `NoPath` / `CapacityExceeded` / `InvalidPort` / `Conflict`.
An explicitly supported user-authored dangling edge (future) would have to
be a separate persisted edge state, not an implicit fallback.

Undo/Redo consumes/replays whole edit transactions, including geometry and
edge/port mutations. A failed transaction does not append history. Repeated
drag previews should not create multiple Undo steps. End-of-gesture,
Escape, focus-out, document replacement and mount retirement are distinct
required cancellation cases.

### 4.2 Coordinates and semantics

- Document positions/sizes and route points: finite **double** world units.
- Rendering: map world to Widget-local CSS/device-independent coordinates;
  the Box applies its own Element transform; do not double-apply transforms.
- Mouse: existing `Event` window coordinates → host Element-local →
  inverse view transform → world. Recalculate hit thresholds from **screen
  pixels** at each zoom/DPI, so a 7-pixel socket handle stays 7 pixels.
- One invertible pan/zoom transform per GraphCanvas; reject singular,
  nonfinite or outside-bounds transforms. Zoom around the pointer.
- Graph objects needing CSS, focus, selection, inspection or accessibility
  retain stable **Box-owned Element/semantic** identities. Connector strokes,
  grid and selection previews can remain atomic RenderCommands. Any future
  virtualization must preserve equivalent semantic focus and accessible
  identity; it must **not** create a second DOM/tree.
- No direct ImDrawList/ImGui Context/Qt QObject or GPU resources across
  Widget boundaries; the dynamic DLL Widget ABI is independently tracked by
  #375 M2/M3/M4.

## 5. Delta invalidation and bounded incremental routing (M1)

**Central correctness trap:** after moving node A, not only edges incident to
A need attention. A may enter a region previously crossed by unrelated edge
B→C. A candidate valid before the edit may be invalid afterward.

1. Take immutable baseline `(document_revision, geometry_revision)` and
   candidate deltas. Compute swept union of changed nodes' old/new rectangles,
   including routing clearance and changed port-stub bounds.
2. Start dirty edges with all incident edges, changed endpoint ports, explicitly
   edited checkpoints and group-boundary edges.
3. Query an index of **all committed route segments** intersecting that swept
   region (spatial index when justified, bounded scan first). Add these edges
   even when neither endpoint changed.
4. Revalidate the dirty set against the **new complete set of rectangles and
   measured terminals**; regenerate routes using an explicitly selected
   existing `route_orthogonal` or `route_polyline` algorithm. A route cache
   key includes endpoint identity, port geometry, clearance/routing options
   and an obstacle/geometry revision or independently validated dependency
   fingerprint. A different node/obstacle cannot reuse stale cached routes.
5. New routes can intersect committed old routes or introduce new lane/crossing
   interactions. If the selected quality policy requires joint interaction
   constraints, expand the dirty closure and recompute to a **bounded fixed
   point**. There is no universal guarantee of global crossing minimality.
6. Rebuild indices only after all candidate nodes/routes pass independent
   validation. Publish atomically under matching input revisions. Keep
   unaffected node coordinates exact; verify non-dirty routes remain valid.
7. On limit/no path/invalid input, preserve the old committed document and
   return a typed status; never publish half-updated positions/routes, and
   never turn a rejected candidate into a quiet straight-line path.

Initial M0 can recompute the entire small graph at commit when necessary:
**correctness first**. M1 should introduce local invalidation only after
a deterministic equivalence/correctness corpus and recorded full-recompute
baseline. `route_orthogonal` default `max_nodes=256` and
`max_routes=1024` are hard resource contracts; a "local" call that ignores
distant obstacles is not a valid way around those limits.

## 6. Async, cancellation, snapshots and performance

A background graph worker receives only immutable document+geometry snapshots,
typed numeric constraints and a cancellation token. It must never read a live
Box tree or render resource. Every result includes document revision, geometry
revision, operation ID and Box mount generation. The UI owner accepts it only
if **all** fields still match the current pending operation; otherwise it
discards the stale result and retains current geometry. Cancellation joins
before owner retirement and must not race a late completion. The expensive
solver is **never** run synchronously per mouse movement.

Benchmarks run in an **existing real** gLayout/GraphCanvas build and
real GUI integration. A first measurement matrix:

| Scale | Density / scenario | Record |
| --- | --- | --- |
| 100 nodes | sparse and dense edges; drag, connect, zoom | frame p50/p95, solver time, rerouted edges, non-dirty position drift, allocations |
| 500 nodes | same + obstacle sweep across unrelated edge | baseline performance **and typed CapacityExceeded where current limits apply** |
| 1,000 nodes | same + repeated undo/redo and cancellation | baseline + budget failures, until independent scaling is qualified |

Frame rate targets (e.g. ~16.7 ms for 60 Hz) are **product goals**, not an
unmeasured pass claim. Keep machine/toolchain/fixture constant for comparable
reports; CPU budgets, sampled snapshots, cancellation latency, dirty-set size,
spatial index cost and memory peaks are all observable. Do not mask large-graph
failure by changing the declared solver options without evidence.

## 7. Groups, subgraphs and graph-specific semantics (M2)

- Model `GroupId`, nesting/parent, child membership, parent-local transforms,
  order, collapsed state and proxy ports as **document data**.
- Group operations preserve stable Node/Edge IDs and old geometry in Undo
  history. Collapse is an explicit graph-view transformation: compute actual
  proxy dimensions and explicit external-port mapping; reroute connections
  via measured boundary ports. Expand restores the original nodes' identities.
- Distinguish **editor-only visual grouping** from a genuine compound obstacle
  in the solver. Existing rectangle routing does not certify arbitrary shaped
  or compound obstacles; unsupported cases return typed errors until #161
  accepts an independently tested new pure algorithm.
- Edge model supports parallel edges, explicit port identity, and self-loops
  at the **document level**. Existing routing may handle some loops, but the
  topology audit explicitly does not; do not apply it to every user edit.

## 8. Milestones and acceptance ownership

| Milestone / tracker | Owner / code location | Minimum objective evidence |
| --- | --- | --- |
| **M0**: Manual GraphCanvas + ToolInteraction | #378 / existing Charts/gUIkits Widget integration; one Box | real native window pointer capture, move/select, pan+zoom, connection, Escape/focus-out cancellation, one Undo step, independent graph instances |
| **M1**: incremental route invalidation | #378 / editor adapter + independent gLayout validators | swept obstacle invalidates unrelated edges, exact measured ports, stable route IDs, correctness against complete reroute, typed rollback, stale-result cancellation |
| **M2**: subgraph / groups | #378; pure new compound primitives only in #161 | collapse/expand with external routes and no lost IDs, Undo/Redo, nested groups, explicit unsupported obstacle status |
| **M3**: scaling / optional dense GPU | #378; #161 for algorithmic scale; #375 for external GPU lease | 100/500/1,000 size + density baseline, p50/p95, capacity failures, memory, consistency; no GPU success claim until independent fence/texture gates |
| Widget SDK / dynamic PluginHost | #375, #31, #298 | separate exact-head CI, installed SDK real downstream, plugin unload/capture leases — **not** inferred from a GraphCanvas demo |

### Required regression corpus

1. Two separate canvases: one drag or cancel never leaks selection/capture
   to the other; mount retirement cancels gestures.
2. Stable ID ordering: node/edge insertion and hash-map permutation produce
   identical candidate geometry for the same stable input IDs.
3. Drag node A over unrelated edge B→C: B→C is invalidated and independently
   validated or edited move is rejected; no silent collision.
4. Pin A + align B/C + avoid rectangles: exact pinned coordinates or typed
   infeasibility; no motion of uninvolved nodes.
5. Port move/resize, parallel links, self-loops, zero-width/NaN geometry,
   duplicate IDs/ports, no path, budget exhaustion: explicitly qualified
   success or typed failure without corrupting the document.
6. Undo/Redo restores node, port, route, group and selection model; stale
   async solver completion never resurrects an old generation.
7. Real GUI screenshot with causal mouse interaction + headless
   independent geometry validator and sanitizer evidence on the **exact
   candidate HEAD**.
8. Assert that an untouched graph retains bytewise-identical positions and
   routes, and that no source, CMake or dependency adds a second layout engine.

## 9. Non-goals / policy

- No additional ImGui or Qt renderer, widget hierarchy, plugin host,
  business graph evaluator, or graphics pipeline.
- No vendored Adaptagrams/ELK source or claims of Cola/ELK functional parity.
- No C11/DSO Widget pointer export: C11 plugin ABI is a separate explicit
  versioned contract after #375 host leases are accepted.
- No fake installer/consumer project, probe CI/CMake, parallel synthetic
  search engine, unconditional MSVC requirement, compiler-version gate, or
  Lean proof gate.
- Linked Widget and SDK acceptance requires downstream and cross-platform
  and real installed downstream are independent qualifications.

## 10. Behavioral references only (no source import)

- [Azzinoth VisualNodeSystem](https://github.com/Azzinoth/VisualNodeSystem):
  nested subareas, reroute sockets, group comments and graph tool behaviors.
- [Poietic Playground](https://github.com/openpoiesis/poietic-playground):
  distinct drag recognizer, captured-tool → grip → active-tool → navigation
  priority, editable document transactions and previews.
- [imgui-node-editor](https://github.com/thedmd/imgui-node-editor):
  lifetime, interaction, deletion, route and draw-order regression style.
- [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo):
  minimal `BeginEdit/EndEdit` delegates, graph/curve/sequencer idioms.
- [EdgeDepth Terminal](https://github.com/edgedepthhq/edgedepth-terminal):
  coherent per-frame data snapshot, bounded owner-thread drain and tool
  input arbitration. Its AGPLv3 source is **not** being imported.

**Source of truth:** this document describes decisions and qualification
criteria. The live implementation state is tracked by issues and Draft PRs
above; a checked-in proposal is not implementation evidence.
