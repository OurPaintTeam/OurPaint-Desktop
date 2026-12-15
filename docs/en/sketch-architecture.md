# Core Sketch architecture and API

`core::sketch::Sketch` represents one parametric 2D sketch in local coordinates.
Include `sketch/Sketch.h` and link `OurPaint::Sketch`. The current `Document`
owns a Sketch through `std::unique_ptr`; other owners can use the same API. A
future sketch feature may add a support plane and a placement transform around
it. Sketch has no document identity, world transform, or persistence format.

## Responsibilities and ownership

```text
Document / App / tools / render scene builder
                    |
                  Sketch
                    |
               Sketch::Impl
                    |
                DCMManager
```

Sketch directly uses DCM as its only solver. Its private nonpolymorphic Impl,
defined in Sketch.cc, owns DCMManager and its model resources. Sketch owns the
implementation lifetime, public ID allocators, validation, and state-replacement
policy. Sketch.h exposes neither DCM types nor solver handles. There is no
backend interface, adapter selection, live geometry mirror, or type index.
Temporary batch records and query values are detached copies, never another
authoritative mutable model.

Impl retains public-to-private handle mappings, immutable entity kinds,
construction flags, public constraint definitions, and resource ownership
metadata. Coordinates come directly from DCM storage. Constraint definitions
describe equations, not a second current geometry model. Internal point-reference
helpers live in sketch/PointElements.h and do not expose DCM handles.

Sketch handles local geometry, edits, constraints, reference interpretation,
queries, solving, diagnostics, and explicit state transfer. Qt, rendering and
graphics APIs, operating-system APIs, selection, screen-space picking, gestures,
undo/redo, clipboard integration, document management, and persistence remain
outside it. Core can therefore serve a future WebAssembly implementation. This
boundary keeps App tools independent of DCM handles.

App's derived viewport marker model and its shared rendering/picking contract
are described in [Constraint visualization](constraint-visualization.md).

Calls on one instance, including const queries and destruction, must be
externally serialized. Returned geometry, vectors, diagnostics, and snapshots
own their data and survive later edits or Sketch destruction. Editing a returned
value does not edit Sketch. Independent instances own independent models and ID
allocators.

## Geometry, identity, and results

Coordinates and lengths use one consistent unit chosen by the owner; Sketch does
not convert units. Angles use radians. `SketchGeometry` is a variant of:

| Value | Fields and edit validation |
| --- | --- |
| `Point2` | Finite `position` |
| `Line2` | Finite distinct `start` and `end`; finite positive length |
| `Circle2` | Finite `center`; finite positive `radius` |
| `Arc2` | Finite `center`, `start`, `end`; distinct endpoints, positive finite radii equal within relative tolerance `1e-9` |

An arc is the counterclockwise start-to-end sweep, strictly between zero and one
full turn. Unsolved query values may have unequal radii after constraint
projection or a failed solve. Queries do not repair the current iterate.
State transfer accepts unequal arc radii, but rejects nonfinite or degenerate
geometry. `entityKind(geometry)` returns its variant kind.

`EntityId` and `ConstraintId` are distinct wrappers around Core ID values.
`get()` exposes the integer; equality and ordering compare values. Nonpositive
IDs are invalid; positive absent IDs produce NotFound. IDs are local to a Sketch
lineage, not globally unique or interchangeable between sketches. Each allocator
is monotonic and never recycles deleted, cleared, or allocated but unsuccessfully
inserted IDs. Updates, solving, and dragging retain identity. Snapshots carry
allocation watermarks, preserving deletion history through transfer. Exhaustion
produces BackendFailure before overflow.

`SketchEntity` contains `id`, owning `geometry`, and `construction`. Construction
is consumer metadata, not a different equation or exclusion from queries, counts,
or solving. Standalone points serve as references and always store `construction = false`,
including when restoring older snapshots. Curves default to false and preserve
their flag across geometry updates unless the caller supplies a new value.

`GeometryRef` identifies an entity, `SubElement`, and a zero-based `index`.
The index selects a NURBS control point for `Control`; all other sub-elements
require index zero (the default, preserving existing two-field references).
Valid point-like references and their within-entity query order are:

| Kind | Point elements |
| --- | --- |
| Point | `Whole` |
| Line | `Start`, `End` |
| Circle | `Center` |
| Arc | `Start`, `End`, `Center` |
| Nurbs | `Control` with indices `0 .. controlPoints.size() - 1` |

Both `pointElements(entity)` and the scoped queries enumerate the same references
and positions. Controls belong to `CurveSubElements` and `All`, never to
`StandalonePoints`. Point reads, drag and constraints reject out-of-range controls
and nonzero indices on other sub-elements before mutation. Equality, ordering,
selection and coincidence-group keys include all three reference fields.

Control indices remain meaningful while the control point order and count are
unchanged. They survive coordinate edits and snapshot/undo/redo transfer, but are
not stable point IDs. Future topology edits must explicitly remap or invalidate
dependent references. Core resolves these references to private DCM point IDs;
the UI never receives solver handles.

Curve Whole references identify curves, not points. Curve endpoints/centers/controls are
private owned resources, not standalone Point entities. Coincident coordinates
or Coincident constraints never merge public reference identities.
`PointElement { GeometryRef ref; Vec2 position; }` exposes references and current
coordinates, not solver topology or coincidence groups.

`Result<T>` contains an owning value or `SketchError { code, message }`;
`Status` is `Result<void>`. Test its explicit boolean conversion before calling
`value()` or `error()`; only the active alternative may be accessed. Successful
`Result<SolveDiagnostics>` still requires checking `diagnostics.status`.

| Error | Meaning |
| --- | --- |
| InvalidArgument | Invalid geometry, enum, ID, incompatible reference, dimension, kind change, duplicate target, or malformed snapshot |
| NotFound | Positive entity/constraint ID does not exist |
| Unsupported | Operation disabled or exact constraint form unsupported |
| BackendFailure | DCM/resource error or identity/handle exhaustion; ordinary edits do not promise rollback |
| SolveFailure | Reserved category; the current implementation does not use it for numerical nonconvergence |

InvalidArgument, NotFound, and Unsupported preflight failures leave the model
unchanged. DCM failure after mutation begins can leave a partial edit.
Result is not a general allocation-exception/out-of-memory recovery mechanism.
No API promises rollback for arbitrary system failures.

## Desktop selection integration

SelectionModel stores an ordered selection of GeometryRef and ConstraintId values.
CursorTool selects a dimension by its constraint ID. Geometry tools use the
geometry references in selection order. Whole selects one entity. Start, End,
Center and indexed Control select its point elements independently.
Selecting a curve does not implicitly select its markers, and selecting a marker
does not select its curve. Coincident points retain distinct references.

Cpu3dPicker projects the points and chords of SketchPrimitives through the view's
Camera3D. RenderSceneBuilder uses those same primitives. SketchProjection maps a
cursor ray back to the XY plane for drawing and dragging.
Dragging right from the press position shows a blue window and selects fully
enclosed line segments, circles, arcs and NURBS. Dragging left shows a green crossing
window that also selects these curves when they touch or cross its boundary.
Both modes select point elements inside or on the rectangle independently of their curves.
RenderSceneBuilder draws base/selected markers from pointElements
and highlights a curve only when its Whole reference is selected. SelectionModel
deduplicates identical references while retaining selection order.

CursorTool captures selected point positions and the cursor position at press.
Whole curves expand to their point elements; overlapping selections are
deduplicated. Every move sends absolute targets (initial positions plus cursor
displacement since press) through dragPoints once, rather than updating geometry
and then calling solve. This keeps targets stable after solver projection and
allows partial arc dragging without submitting a noncircular geometry update.
CursorTool explicitly requests `TangencyDragPolicy::SwitchLineSide`, with a
four-logical-pixel side-switch tolerance converted to sketch units at the current
view scale. Crossing the supporting line beyond that band can switch an affected
line/circular-curve tangency side. This App policy uses requested positions after
Fix/coincidence projection and before the drag solve; it is separate from Core's
default branch-preserving policy. It does not switch internal/external circle
tangency. A changed tangency branch counts as a model change even when final
coordinates are unchanged.
A single Circle Whole selection edits the radius and calls solve; Circle Center
drags the center instead. Solve diagnostics are checked for convergence. The first
failed step stops further mutation until release/cancellation; one gesture report
retains the failure and any geometry changes. Detached entity queries at the first
actual step and at gesture end identify changes (including solver movement of
unselected geometry) and suppress successful unchanged gestures. They are not
rollback snapshots and are not performed on every mouse move. Release and
cancellation discard gesture targets; cancellation does not restore geometry.
Shift rectangle selection combines the initial selection
with the current rectangle hits, without retaining hits from earlier rectangles.

Dimension dragging is a separate presentation gesture in CursorTool. It picks
the view's ConstraintLayout and updates geometry-relative label placements in ConstraintPresentationState,
without editing Sketch or calling solve. Release commits the placement; cancellation
restores the previous placement or automatic layout. This presentation preview
does not change the geometry-drag cancellation contract above. Hover and drag
feedback use constraint IDs in OverlayModel. Selection stays highlighted after
release. Delete removes selected dimensions and geometry in one undo step.

### Active tool synchronization in App

SketchEditor owns the active ToolId as well as the tool pointer. Different modes
can share one tool instance, so UI state uses activeToolId(), not pointer identity.
selectTool() updates the tool and its parameters before synchronously notifying
the single ToolChangedCallback subscriber when the ToolId changes. Installing the
callback does not replay the current state.

UIController subscribes when creating each document view and forwards the stable
ViewId and ToolId through the optional IUIObserver. The Qt UIObserver and
QtUIController translate ToolId into UI enums and update the toolbar of the window
that displays that view. A window's visible view is independent of keyboard focus
in another window. Activating a view explicitly presents its current tool.
Callbacks are disconnected before view removal. SketchEditor and ViewportController
do not depend on Qt or ProjectManager; Escape uses the same selectTool() notification
path. See [Qt client integration](qt-client.md) for ownership and persistence.

### Constraint interaction in App

Toolbar requests are translated into `ConstraintRequest` values by the Qt binder
and forwarded through UIController to the requested document's SketchEditor.
SketchEditor is a coordinator, not an IInteractionTool. Its key dispatcher maps
the constraint shortcuts to the same requests and forwards other keys to the
active tool. Escape first cancels pending tool input, then exits an empty tool.

ConstraintActions owns the shared preparation/application path over a borrowed
Sketch. Preparation is read-only: it checks compatible partial input, exact
arity and numeric values.
A ready preselection is applied immediately without changing the active tool;
an empty or compatible partial selection starts ConstraintTool or DimensionTool.
Invalid/ambiguous selections and unsupported operations return without changing
the mode. No subset is silently chosen from a larger selection.

ConstraintTool collects geometric-relation inputs; DimensionTool remains a
separate interaction tool for dimensional inputs. Both borrow ConstraintActions,
the picker and OverlayModel. Their pending references are detached from shared
SelectionModel and highlighted through `constraintRefs_`; successful application
clears those inputs and retains the active mode for repetition. A whole line
receives Length, while two point-like references receive Distance, including
line endpoints. ConstraintRequests use sketch units and radians.

Line-only relations pick whole lines; Equal/Tangent pick whole curves without
endpoint priority. Coincident/Fix pick point elements, while Dimension retains
point priority so choosing a line endpoint creates a point-distance input.
Tangent accepts a whole line and Circle/Arc in either selection order, or any
pair of Circle/Arc curves. Creation chooses the initial branch from their current
geometry and stores it in Core. This relation applies to the complete supporting
line/circles: it does not join endpoints or limit contact to the selected segment
or arc span.
Concentric selects two whole circular curves (Circle/Arc), including mixed pairs;
point elements, centers and lines are rejected. Curve picking keeps endpoints
and centers from replacing the intended whole-curve operands.
Symmetric accepts two point elements and one whole axis line in any selection
order, or three point elements with the center selected last. Partial selections
remain pending until the third distinct reference is supplied. Interactive picking
prefers point elements, then whole lines; click a line interior to select an axis.

Midpoint accepts one point-like reference and one whole line in either selection
order. App stores them as point then segment. With a point pending, picking
prefers whole lines; with a line pending, it prefers point elements. A ready
preselection applies through the same ConstraintActions path as interactive input.
The existing Midpoint toolbar signal is routed through QtUIController.

ConstraintTool creates point-to-point Coincident through the atomic
`addConstraint(definition, options)` overload. Sequential selection targets the
second point's original position; two preselected point elements target their
original midpoint. App computes this position before insertion and uses
`TargetPolicy::Prefer`. A successful operation clears the pending input and
creates one history entry. A failed operation restores the model and retains
input for retry. These guarantees apply to this overload; ordinary insertion
still does not promise rollback after a backend failure.
The FixUnfix toolbar button currently creates point Fix only; unfix is not
implemented. Buttons for relations absent from the public Core API report
unsupported operations. Sketch validates Equal/Tangent definitions during insertion.
Toolbar visual activation is still controlled by the UI submodule independently
of successful application or the editor's active mode.

OverlayModel separates `clearPreview()` from `clearSelection()`. Tool preview
cleanup preserves shared selection; `clear()` explicitly clears both.

### Action reporting and UI notifications

`src/app/editor/ActionReport.h` is a small detached outcome value, not a command
or event bus. It owns the operation kind, requested batch counts, confirmed
entity/constraint IDs, rejection reason, operation error, solve error and optional
`SolveDiagnostics`. `ModelChange` distinguishes Unchanged, Changed and
PotentiallyChanged. Ordinary DCM mutation failure is conservatively potentially
changed; read-only preparation errors are unchanged. Confirmed insertion stays
changed even if subsequent solving fails.

Tool mouse/key handlers return `std::optional<ActionReport>`; previews, partial
input, empty deletion/paste and unchanged successful dragging return no report.
Cancellation returns a handled flag and an optional completed gesture report.
ViewportController routes mouse events through SketchEditor, which delivers all
tool, keyboard and toolbar reports through one synchronous
callback. Ready toolbar/key constraints use the same ConstraintActions path as
interactive tools and Alt-click coincidence. Batch deletion/paste returns one
summary; paste retains confirmed entity IDs and each confirmed constraint ID
even if a later insertion/solve fails. Sketch does not expose successful-prefix
IDs for a failed entity batch, so reports do not invent those IDs.

`src/app/ui/ActionReportPresenter` owns translation and message formatting and
calls the existing text-based `UI::ProjectManager::addNotification`. For example,
confirmed insertion with failed diagnostics reads “Constraint added, but the
solver did not converge.” Convergence is never described as fully constrained;
missing diagnostics remain unavailable. Core and tools contain no notification
widgets or Qt values. Technical error messages remain owned by the report.

Application owns DocumentViews with `unique_ptr`. Each editor callback borrows
UIController and its originating Document only for synchronous delivery. The
presenter reads that document's current name at delivery instead of the active
tab and includes it in the text for the notification API's shared-window fallback.
UIController disconnects callbacks and removes viewport sinks before close
or shutdown destroys views; closing drops pending feedback rather than routing
it to another document. Parameter dialogs retain a document identity and resolve
only live views, so renames keep the request associated and closed views receive
no delayed edit. The binder is destroyed before UIController during shutdown.

## Creation and constraint validation

The [constraint API proposal](../ru/sketch-architecture.md#предлагаемый-публичный-интерфейс-sketch)
describes proposed atomic edits, drag outcomes and on-demand analysis. The tables below describe the current API.

| Function | Result and behavior |
| --- | --- |
| `Sketch()` | Constructs an empty Sketch owning one DCM model; construction exceptions propagate |
| `~Sketch()` | Releases Impl and DCM resources; detached values survive |
| `validateConstraint(definition) const` | Checks the definition's fields and geometry references in the current sketch. Read-only. |

Sketch is noncopyable and not movable; transfer state explicitly. Geometry and
constraint types, edits, solve and drag have one fixed Sketch contract. There is
no per-instance support flag set or solver selection API. Use validateConstraint
to validate a complete constraint definition, including its references and values.
Unavailable diagnostics are represented by empty optionals in SolveDiagnostics.
CMake always links Sketch to DCM and has no solver-selection options or definitions.

## Entity and point-element queries

Queries are read-only and return current, possibly unsolved values. Entity and
constraint collections use ascending public IDs, even after importing an
arbitrarily ordered snapshot. Point elements use ascending entity ID and the
within-entity order above. There are no borrowed views or stable iterators.

Let N be public entities, M public constraints, K selected entities, B batch
inputs, and P total private records. Metadata scanning is O(N). Each geometry
read uses a bounded number of native map lookups, O(log(P + 1)). Bulk geometry
queries therefore cost O(N + K log(P + 1)), not a type-index lookup. Each entity
has at most three point elements.

| Function | Result, errors, and cost |
| --- | --- |
| `entity(id) const` | Result of SketchEntity; positive existing ID required. InvalidArgument/NotFound/native read failures. O(log(N + 1) + log(P + 1)) |
| `entities() const` | Result of vector of all SketchEntity values, including metadata. Empty success; O(N log(P + 1)) time, O(N) result space |
| `entities(kind) const` | Same result, filtered in Impl before geometry reads. Unknown kind is InvalidArgument; empty matches succeed. O(N + K log(P + 1)) time, O(K) result space |
| `points()`, `lines()`, `circles()`, `arcs()` const | Delegate to entities(kind), with identical errors/ownership/order/cost. points() includes only standalone Point entities |
| `pointPosition(ref) const` | Result of Vec2; existing entity and compatible point-like sub-element required. Nonpositive ID/incompatible sub-element is InvalidArgument, absent entity NotFound. Reads one entity: O(log(N + 1) + log(P + 1)) |
| `pointElements() const` | Result of vector of PointElement; union of standalone points and curve sub-elements, equivalent to scope All |
| `pointElements(scope) const` | Same result; StandalonePoints, CurveSubElements, or All. Unknown scope is InvalidArgument. Impl scans metadata and reads only matches without a full entity collection: O(N + K log(P + 1)) time, O(K) result space |
| `pointElements(entityId) const` | Same result for that entity's valid elements. InvalidArgument/NotFound/native read errors as entity(). O(log(N + 1) + log(P + 1)); at most three values |
| `entityCount() const` | size_t, public records, O(1), no geometry read/allocation |
| `entityCount(kind) const` | Result of size_t, public count by kind; unknown enum InvalidArgument. O(N) metadata scan, constant extra space |
| `constraintCount() const` | size_t, public constraints, O(1), excludes intrinsic equations, anchors, and private resources |

Native query failures may produce BackendFailure; C++ allocation exceptions are
subject to the general limitation above. Queries never invoke solve or enforce
geometry validity, even when constraints are dirty or a current iterate is invalid.

```cpp
using namespace core::sketch;
auto queried = sketch.lines();
if (queried) {
    for (const SketchEntity& entity : queried.value()) {
        const Line2& line = std::get<Line2>(entity.geometry);
        // Use entity.id, entity.construction, line.start, and line.end.
    }
}

auto elements = sketch.pointElements(); // Standalone points plus curve elements.
if (elements) {
    for (const PointElement& point : elements.value()) {
        // Use point.ref for constraints/drag, point.position for display.
    }
}
```

## Geometry edits and batches

Ordinary mutations defer numerical solving. Hard fixed/coincident projection can
alter geometry and neighbors as described below. Updates are initial guesses,
not rigid transformations or solver group drag.

| Function | Result and side effects |
| --- | --- |
| `addEntity(geometry, construction = false)` | Result of EntityId; validates geometry/support/capacity, allocates ID, inserts native resources and any intrinsic arc equation |
| `addPoint(p)` | Same result; Point2 with construction false |
| `addLine(start, end)` | Same result; nondegenerate Line2 with construction false |
| `addCircle(center, radius)` | Same result; positive-radius Circle2 with construction false |
| `addArc(center, start, end)` | Same result; circular counterclockwise Arc2 with construction false; note parameter order |
| `updateEntity(id, geometry, construction = std::nullopt)` | Status; same-kind only. Omitted/nullopt construction preserves metadata; explicit bool remains supported. ID and referencing constraints survive |
| `setConstruction(id, construction)` | Status; changes existing metadata only. No geometry resubmission/read, projection, equation change, or solve. O(log(N + 1)) |
| `removeEntity(id)` | Status; removes entity, its private resources/intrinsic constraints, and all public constraints referencing Whole or any sub-element |
| `addEntities(std::span<const EntityCreation> input)` | Result of vector of EntityId; inputs contain geometry and construction defaulting false; output IDs match input order |
| `updateEntities(std::span<const EntityUpdate> input)` | Status; inputs contain ID, same-kind geometry, and optional construction. Omission preserves pre-batch metadata |
| `moveEntities(std::span<const EntityId> ids, Vec2 offset)` | Status; translates current geometry proposals by a finite local offset through updateEntities. Preserves IDs, construction and constraints; circle radii stay unchanged. Empty batches succeed; invalid/duplicate IDs or invalid resulting geometry fail before mutation. No numerical solve; DCM projection rules still apply |
| `removeEntities(std::span<const EntityId> ids)` | Status; removes targets in order, cascading their public constraints |
| `clear()` | Status; removes all public entities/constraints and associated private resources in place. Retains Impl and public watermarks; empty/repeated clear succeeds. No solve/state replacement |

Creation rejects invalid geometry with InvalidArgument. Updates additionally
reject kind changes/duplicate targets with InvalidArgument and missing IDs with
NotFound. Removal and metadata edits require positive existing IDs.
Clear is supported. Native errors/capacity failures produce
BackendFailure. Singles use the same geometry batch validation/mutation path.

### Batch validation and failure boundaries

Sketch validates the complete input before ID allocation or native mutation:
geometry validity, same-kind updates, existing IDs, duplicate update/removal
targets and public creation ID capacity. Repeated geometry
in creation is valid; creation has no target IDs. Empty batches succeed without
native mutation or advancing watermarks.

Preflight InvalidArgument, NotFound, and Unsupported never partially apply the
batch. Public ID exhaustion also fails before allocation. Following preflight,
mutation proceeds in input order and stops at the first DCM error. There is
no rollback on BackendFailure: earlier edits can remain, and a failing native
operation can itself have partial effects. Query the model to recover. Creation
allocates the whole batch's IDs before native insertion; all stay consumed if insertion
fails. Its error result does not list successfully inserted IDs; entities() can
inspect the remaining public model. Allocation/system exceptions have no separate
transactional recovery guarantee.

No snapshots, Impl recreation, persistent point mirror, or transaction log
are used for batches. Temporary records/descriptors use O(B) space. Creation
prevalidation costs O(B); update/removal duplicate detection costs
O(B log(B + 1)) plus B entity reads. Native edits include handle lookup and graph
maintenance costs, with no constant-time-per-input guarantee.

DCM uses native updateFigures for mixed updates. It prevalidates descriptors,
resolves fixed/coincident state once, applies input order, and synchronizes
coincident coordinates once. GLOBAL mode does not numerically solve. Within a
line Start precedes End; within an arc Start precedes End precedes Center. The
last proposal to an unfixed coincidence group wins, including distinct references
inside one input geometry. A group with Fix ignores coordinate proposals and
retains native fixed representative/anchor behavior. Contradictory Fix targets
are handled by explicit solve, not batch validation. Projection can make curves
degenerate or arcs noncircular.

Addition/removal use direct Impl loops: private endpoints/centers are
exclusively owned, and neither operation numerically solves. Removal scans public
constraints per entity, O(B M) reference visits in the worst case. DCM may also
rebuild component/equation caches after removals; it does not recreate Impl.

Clear calls DCMManager's native clear to release model/caches and clears public
records. Its cost is proportional to private model/cache size. Counts become
zero on success. Clear has no DCM-failure
rollback guarantee.

```cpp
const std::array<EntityCreation, 2> input{{
    {Line2{{0, 0}, {5, 1}}, false},
    {Circle2{{8, 3}, 2}, true},
}};
auto added = sketch.addEntities(input);
if (added) {
    // Several edits/constraints can precede this one numerical solve.
    auto solved = sketch.solve();
    if (solved && solved.value().status == SolveStatus::Converged) {
        // Consume solved geometry.
    }
}

if (added) {
    // Metadata edit without geometry resubmission or solving.
    Status changed = sketch.setConstruction(added.value()[0], true);
    if (!changed) { /* Handle changed.error(). */ }
}

Status cleared = sketch.clear(); // Same Impl; IDs stay above consumed values.
if (!cleared) { /* Inspect the current model and cleared.error(). */ }
```

For update batches, use EntityUpdate{id, geometry, std::nullopt} to preserve
construction or an explicit bool, call updateEntities(updates), then inspect its
Status before the one explicit solve.

## Constraint API

ConstraintDefinition contains type, refs, optional dimension value, optional
fixedPosition, and optional `TangencyBranch tangencyBranch`. References must
exist and match these forms. Two-reference
constraints require distinct GeometryRefs even when coordinates coincide;
Symmetric requires all three references to be distinct. Only
dimensional types accept value; only Fix requires finite fixedPosition.
Unexpected/missing fields are InvalidArgument.

| Constraint | References and values |
| --- | --- |
| Coincident | Two point-like refs |
| Concentric | Two distinct whole Circle/Arc refs in any combination; equal centers, independent radii; no value or fixedPosition |
| Midpoint | Point-like ref followed by one whole finite line segment; `p = (start + end) / 2`; no value or fixedPosition |
| Horizontal, Vertical | One whole line |
| Parallel, Perpendicular | Two whole lines |
| Distance | Two point-like refs; finite nonnegative length including zero |
| HorizontalDistance, VerticalDistance | Two point-like refs; second-minus-first X/Y coordinate equals a finite nonnegative value, including zero |
| Length | One whole line; finite positive length |
| Angle | Two whole directed lines; unsigned finite angle in `[0, pi]` radians |
| Equal | Two whole lines, or two whole circular curves (Circle/Arc) |
| Radius, Diameter | One whole circular curve; finite positive length |
| Tangent | Whole line and Circle/Arc in either order, or any two whole Circle/Arc curves; optional compatible tangencyBranch; complete supporting curves |
| Fix | One point-like ref with explicit finite fixedPosition; target survives edits, failed solves, and transfer |
| Symmetric | Two point-like refs followed by a whole axis line or a point-like center; no value or fixedPosition |

`TangencyBranch` is a Core value, independent of DCM. `PositiveSide` and
`NegativeSide` apply to a line and circular curve. Positive means the circular
center is left of the directed line from Start to End; negative means right.
The sign is `cross(end - start, center - start) / length(end - start)`, regardless
of operand selection order. `External`, `FirstContainsSecond` and
`SecondContainsFirst` apply to two circular curves; containment follows the
stored reference order. A containing curve must have a strictly larger radius.

When creation omits tangencyBranch, Core resolves and stores one from current
geometry. A line uses the signed center distance, with PositiveSide as the
deterministic choice on the line. Two circular curves choose the nearest
admissible tangency distance: the radius sum for external, or the absolute radius
difference for internal. Ties choose External, and equal radii exclude internal
tangency. Arc centers and radii come from their supporting circles.

Queries and snapshots expose the resolved branch. Rebuilding translated
requirements preserves it. An update with unchanged references and an omitted
branch retains the current branch; changed references trigger initial inference
again. An explicit branch changes that intent without a numerical solve.
Incompatible branches and tangencyBranch on a non-Tangent definition are invalid.

DCM's generic `lineCircleTangent(line, circularCurve, side)` and
`circleCircleTangent(first, second, kind)` cover Circle/Arc combinations. The
former applies to the infinite supporting line and the latter to complete
supporting circles. Contact outside the segment or arc span is permitted, and
endpoint coincidence requires a separate relation. Finite-domain/endpoint
tangency is not provided by this API.

Midpoint maps directly to DCM's `pointAtMidpoint(pointId, lineId)`, with two
independent linear coordinate equations. The point may be standalone or a curve
endpoint/center. Constraint updates, removal, entity deletion and snapshot transfer
use the ordinary constraint lifecycle. Core still rejects zero-length line inputs
on creation, update and state transfer, even though DCM's midpoint equations
permit a collapsed segment. Referring to the segment's own endpoint is allowed
algebraically and can collapse it during solve; the geometry validation rejects
such a result as nonconverged.

This is a persistent segment relation. It differs from a one-solve target at
the midpoint of two selected points and from a snap-only midpoint. The
[sketcher specification, SK-CON-018](sketcher-specification.md#92-geometric-relations)
also describes explicitly named half-parameter, half-sweep and half-length sites;
these measures can differ on curves and are not supported by this relation.
Three-point affine midpoint can already be expressed as Symmetric about a point,
with the midpoint as its third reference. A full circle has no unique midpoint
without a selected finite interval and traversal.

| Function | Result, errors, side effects, and cost |
| --- | --- |
| `validateConstraint(definition) const` | Checks fields, references and geometry kinds for this constraint type. Returns a Status. |
| `addConstraint(definition)` | Result of ConstraintId; preflights/capacity-checks, allocates ID, installs equations/private resources. No solve; allocated ID remains consumed after DCM failure |
| `addConstraint(definition, options)` | Result of ConstraintSolveResult; inserts and solves atomically with transient targets. Convergence returns the inserted ID and diagnostics; nonconvergence returns Failed diagnostics without an ID and restores the model. Success creates one history entry |
| `updateConstraint(id, definition)` | Status; existing ID and valid supported replacement required. Retains public ID; may replace only translated equations/anchors, no numerical solve |
| `removeConstraint(id)` | Status; requires existing positive ID; removes equations/private anchors without numerical solve |
| `constraint(id) const` | Result of SketchConstraint with owning definition. Nonpositive ID InvalidArgument, absent ID NotFound. O(log(M + 1)) plus bounded definition copy |
| `constraints() const` | Result of vector of SketchConstraint, ascending IDs, empty success. O(M) copy/result space, no solve |

Constraint mutations can update native aliases/fixed state, with geometry
projection or explicit solving enforcing equations. Mutation cost depends on
graph maintenance and translated resources. Unsupported preflight is unchanged
state; BackendFailure has no ordinary-edit rollback. The overload taking
SolveOptions also covers insertion and solving with rollback. There are no
filtered constraint queries in this revision.

### Transient solve targets and atomic insertion

Sketch exposes one constraint insertion name, `addConstraint`; it has no
Coincident-specific placement method or placement enum. The caller computes a
desired position and supplies `PointTarget { GeometryRef point; Vec2 position; }`
through `SolveOptions::pointTargets`. The borrowed span is used only during the
synchronous call. Targets may reference standalone points, curve endpoints,
centers, or NURBS controls. A target on a Coincident member applies to its complete
native alias group, independent of the group's representative ID.

`TargetPolicy::Require` accepts only a solution that reaches every target.
`TargetPolicy::Prefer` first holds the target coordinates during solving; if that
attempt fails, DCM restores the prepared geometry and retries without temporary
locks. Persistent Fix constraints remain active in both attempts. Targets never
create public constraint IDs, appear in snapshots, or survive the call. A
nonconverged attempt is not a proof that the target is mathematically impossible.

`SolveDiagnostics::targetsSatisfied` is populated when targets are supplied.
`usedFallback` reports whether the attempt without temporary locks was used.
Always check `status` as well: reaching a coordinate alone does not mean all
persistent constraints are satisfied. Prefer can converge with
`targetsSatisfied == false`, for example when a fixed group cannot reach the
requested position.

Ordinary `addConstraint(definition)` retains native alias/fixed projection and
does not solve. Its intermediate coordinate choice can depend on private IDs.
For interactive insertion, `addConstraint(definition, options)` captures the
pre-edit state, inserts the constraint, then applies targets to the merged groups
before numerical solving. The target must therefore be captured before insertion.
Only a converged operation is committed, with one history entry. Nonconvergence
restores geometry and constraints and returns an empty
`ConstraintSolveResult::constraint` with Failed diagnostics; validation/backend
errors return a failed Result. A failed operation creates no history entry.

ConstraintTool uses this overload only for point-to-point Coincident. Coincident
between a point and a curve keeps its separate point-on-curve meaning; it does
not merge their coordinates. Ordinary insertion remains available for consumers
such as clipboard reconstruction that do not request placement.

## Solve and drag

`solve(options = {})` returns Result of SolveDiagnostics. DCM errors may produce
BackendFailure. Native solve failure or failed geometry/constraint validation
produces SolveStatus::Failed. Validation includes saved tangency branches, regular
supporting geometry and equal endpoint radii for arcs. With point targets, the
result additionally reports target satisfaction and whether Prefer used its
unlocked retry, as described above.
Solving retains public topology/IDs but can alter unconstrained coordinates.
Failed attempts can retain their iterate, including invalid/degenerate geometry;
queries expose it.

drag(const DragRequest&) performs one synchronous best-effort step on a
point-like reference toward finite target. Nonfinite target, nonpositive ID, or
incompatible sub-element is InvalidArgument; absent entity NotFound.
Results/errors match solve. Coordinates change without public
ID/topology changes or creating persistent constraints, and failed iterates can remain.
Target is a preference, not a guaranteed coordinate. There is no gesture session,
cancellation, or history in Core. Do not call solve after drag: drag already
solves with the selected coordinates preferred, while an ordinary solve has no
drag preference. Check both the Result and diagnostics.status.

dragPoints(std::span<const DragRequest>) prevalidates all requests before mutation
and applies all point targets in one DCM batch. Identical GeometryRef targets
are rejected with InvalidArgument; distinct coincident references remain distinct
and can compete (DCM uses the last proposal to an unfixed coincidence group).
Empty input is a no-op with default diagnostics; it does not solve a dirty sketch.
Whole curves must be expanded to their point elements by the caller. This is
best-effort simultaneous point dragging, not a rigid group transformation.

Both drag entry points accept optional `DragOptions`. Their default
`TangencyDragPolicy::Preserve` keeps stored tangency branches.
`SwitchLineSide` permits only line/circular-curve side changes, with a finite
nonnegative `sideSwitchTolerance` in sketch units; the default tolerance is zero.
Core first applies the requested point targets without solving, including native
Fix/coincidence projection. It then examines affected supporting lines and
circular centers. Only a signed distance beyond the opposite side's tolerance
band changes the stored side. The effective band is
`max(sideSwitchTolerance, 1e-9 * (1 + radius))`. Degenerate proposed lines retain
their branch; valid short lines use the same side test. The complete target batch
receives a native drag solve. This avoids deciding from coordinates already
projected back onto the old tangency branch. Whole-curve motion and center/endpoint targets share that
path. Circle/circle containment and external/internal branches remain unchanged.
SwitchLineSide is an explicit caller policy; no mouse or screen units enter Core.
Branch edits have the same ordinary-edit failure semantics as geometry edits:
there is no gesture rollback or undo transaction.

Native drag may temporarily lock a requested center that cannot satisfy tangency,
for example inside the side-switch band with a fixed or equal radius. After the
batch, each touched component with an unsatisfied Tangent receives at most one
retry without the temporary cursor locks. This is a component solve, with no
global solve or full model reconstruction. It allows the result to stop short of
an unreachable cursor while preserving hard conditions. A failed retry or remaining
tangency violation reports Failed. Retry cost depends on the affected components;
the ordinary path does not pay for another solve when their tangencies are satisfied.

Optional degreesOfFreedom, conflictingConstraints, and redundantConstraints
mean unavailable when absent, not zero DOF or an empty diagnosis. Diagnostics use
public constraint IDs. Failure to converge alone is not proof of conflicts.
Numerical convergence, graph preparation, and equation structure determine solve
and drag cost; there is no fixed linear-time bound.

DCM uses its stable-address manager incrementally. Arcs contribute an internal
equal-radius equation. DCM can compute local degrees of freedom for the whole model,
including free geometry. Sketch currently skips that query. Native point dragging
returns a convergence flag. Sketch currently uses the tangency retry and branch checks to report drag status.
Impl uses updatePoints in DRAG mode for the complete target batch, then restores
GLOBAL mode after any required component retries, including on exceptions.
dragPoints() validates saved tangency branches, regular support geometry and arc
endpoint radii; a failed retry or tangency violation produces Failed. Ordinary
solve and targeted solve additionally require native convergence. Consumers
check Result and diagnostics.status. Failed side switches may retain the changed branch
and seeded geometry; no rollback was added.
DCM's native angle equations also use radians.

## Snapshots and state replacement

| Function | Behavior and failure contract |
| --- | --- |
| `snapshot() const` | Result of SketchSnapshot: detached current entities/constraints and both watermarks including deleted IDs. No solve; geometry query cost plus O(M) copy, O(N + M) result space |
| `replaceState(snapshot)` | Status; stages a fresh DCM Impl, validates/inserts state, and swaps only after full success. No implicit solve |

Watermarks must be nonnegative and cover every positive unique ID. Geometry must
be finite/nondegenerate; unequal arc radii are accepted during transfer. Constraint
definitions/references and DCM support are validated. InvalidArgument,
NotFound, Unsupported, or reported BackendFailure preserves the original model
and Impl; the candidate is discarded. Destination allocator watermarks become the
maximum of current/imported watermarks. Import can reinstall old IDs explicitly
supplied by the snapshot: intentional state restoration, not recycled allocation.
Owners must manage lineage when importing unrelated state.

Only replacement temporarily constructs another DCM Impl. It uses
O(N + M) staging space, geometry reads, and native insertion costs, not guaranteed
linear-time reconstruction. No numerical caches, document context, or persistence
schema transfer. Nonfinite/degenerate failed iterates can be rejected without
destroying the source.

## DCM capabilities

| Operation | DCM |
| --- | --- |
| Point/Line/Circle/Arc CRUD; metadata, counts, clear | Supported |
| Geometry batches; point queries/scopes | Supported |
| Coincident, Horizontal, Vertical, Parallel, Perpendicular | Supported |
| Concentric for Circle/Circle, Circle/Arc and Arc/Arc | Supported through coincidence of the owned center points |
| Symmetric about an explicit line or point | Supported; horizontal and vertical axes use line entities |
| Midpoint of a finite line segment | Supported through native pointAtMidpoint; point-like ref first, whole line second |
| Distance, HorizontalDistance, VerticalDistance, Length, Angle, point-like Fix | Supported |
| Equal line lengths/circular radii; Radius/Diameter | Supported |
| Whole-curve Tangent | Supported for line/Circle/Arc and every pair of circular curves; saved side or external/containment branch, complete supporting curves |
| Constraint update/remove; solve; point-like drag | Supported; see current convergence-reporting limitation above |
| Snapshot/replacement | Supported for valid DCM definitions |
| Whole-sketch DOF, diagnosed conflicts/redundancy | Unavailable |
| Unsolved Fix/Coincident update projection | Native hard projection |

Sketch does not support arbitrary whole-curve Fix, rigid whole-entity/group drag,
point-on-curve coincidence, or edit transactions. DCM limits
constraints to translations with established semantics.

The ToolBar exposes Distance, H/V Distance, and Angle through App's DimensionTool.
H/V Distance selects two point-like references, picks X when `abs(dx) >= abs(dy)`
and Y otherwise, and orders the references along the positive chosen axis. The
stored constraint retains that axis across subsequent geometry edits. Angle
selects two whole directed lines; the UI accepts degrees and App converts to
radians before preparing the constraint.

## Architecture assessment and follow-up proposals

Computational interpretation and direct DCM ownership stay in Core.
Filtering/counts use metadata and avoid coordinate reads for nonmatches.
Shared reference rules serve constraint/drag validation and point queries;
Impl alone translates to DCM handles. DCM uses native mixed batches and direct
add/remove loops. No duplicate live geometry, persistent point mirror, type
index, UI policy, or dependency was added. App consumers use the fixed Sketch
contract, including explicit bool metadata updates.

Deliberate limitations remain: query copies/scans, repeated removal constraint
scans, and no DCM-failure rollback. Public capacity is preflighted; native
capacity/errors can fail after editing begins. The current solve/drag TODO leaves
convergence reporting incomplete. The API promises neither exact edit targets
nor thread-safe shared-instance access.

Useful future APIs include constraint queries by type/reference and batch
constraint edits with explicit failure semantics. Measured App demand may justify
revisions or geometry deltas. DCM-failure injection would improve partial-edit
coverage; transactions need an explicit recovery design. Trustworthy DCM diagnosis
remains future work. Rigid group drag and cancellation rollback need
additional solver semantics and App session policy. Versioned persistence/document identity
remain outside the in-memory API.

SketchGTEST contains CRUD, diagnostics, drag, snapshot, and state-replacement
cases for the directly constructed DCM Sketch. Behavioral tests, the
application, full builds, and CI were not run for this refactor; runtime behavior
is unverified.
