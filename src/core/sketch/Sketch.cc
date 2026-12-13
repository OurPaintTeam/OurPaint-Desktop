#include "Sketch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <stdexcept>
#include <type_traits>

#include "../../app/editor/snap/SnapSystem.h"
#include "DCMManager.h"
#include "PointElements.h"

namespace core::sketch {
namespace {

namespace dcm = OurPaintDCM;
namespace du = OurPaintDCM::Utils;

template <class T, class F>
Result<T> checked(F&& operation) {
    try {
        return Result<T>::success(operation());
    } catch (const std::exception& error) {
        return Result<T>::failure(ErrorCode::BackendFailure, error.what());
    }
}

template <class F>
Status checkedStatus(F&& operation) {
    try {
        operation();
        return Status::success();
    } catch (const std::exception& error) {
        return Status::failure(ErrorCode::BackendFailure, error.what());
    }
}

Vec2 subtract(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}
double length(Vec2 v) {
    return std::hypot(v.x, v.y);
}
bool near(double actual, double expected) {
    return std::isfinite(actual) && std::abs(actual - expected) <= 1e-6 * (1.0 + std::abs(expected));
}

bool finite(Vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); }
double distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

Status invalid(const char* message) {
    return Status::failure(ErrorCode::InvalidArgument, message);
}

Status validateGeometry(const SketchGeometry& geometry, bool transferring = false) {
    const bool valid = std::visit(
        [transferring](const auto& g) {
            using T = std::decay_t<decltype(g)>;
            if constexpr (std::is_same_v<T, Point2>) {
                return finite(g.position);
            } else if constexpr (std::is_same_v<T, Line2>) {
                const double length = distance(g.start, g.end);
                return finite(g.start) && finite(g.end) && std::isfinite(length) && length > 0;
            } else if constexpr (std::is_same_v<T, Circle2>) {
                return finite(g.center) && std::isfinite(g.radius) && g.radius > 0;
            } else if constexpr (std::is_same_v<T, Arc2>) {
                const double a = distance(g.center, g.start);
                const double b = distance(g.center, g.end);
                return finite(g.center) && finite(g.start) && finite(g.end) && std::isfinite(a) && std::isfinite(b) && a > 0 && b > 0 && g.start != g.end &&
                       (transferring || std::abs(a - b) <= 1e-9 * std::max(a, b));
            } else {
                return true;
            }
        },
        geometry);
    return valid ? Status::success() : invalid("Geometry must be finite and nondegenerate; arc endpoints must have equal positive radii");
}

using detail::pointLike;

// For three points or three lines the last reference is the center or axis.
std::optional<size_t> symmetryAxis(const std::array<EntityKind, 3>& kinds) {
    for (size_t axis : {2u, 1u, 0u}) {
        if ((kinds[axis] == EntityKind::Point || kinds[axis] == EntityKind::Line) &&
            kinds[(axis + 1) % 3] == kinds[(axis + 2) % 3] && kinds[(axis + 1) % 3] != EntityKind::Nurbs) {
            return axis;
        }
    }
    return std::nullopt;
}

bool validKind(EntityKind kind) { return static_cast<size_t>(kind) < std::variant_size_v<SketchGeometry>; }

Circle2 supportCircle(const SketchGeometry& geometry) {
    if (const auto* circle = std::get_if<Circle2>(&geometry)) {
        return *circle;
    }
    const auto& arc = std::get<Arc2>(geometry);
    return {arc.center, distance(arc.start, arc.center)};
}

std::optional<double> signedLineDistance(const Line2& line, Vec2 center) {
    // Normalize before taking the cross product, using wider intermediates for
    // finite coordinates whose products would overflow double.
    const long double dx = static_cast<long double>(line.end.x) - line.start.x;
    const long double dy = static_cast<long double>(line.end.y) - line.start.y;
    const long double size = std::hypot(dx, dy);
    if (!(size > 0) || !std::isfinite(size)) {
        return std::nullopt;
    }
    const double result = static_cast<double>((static_cast<long double>(center.y) - line.start.y) * (dx / size) -
                                              (static_cast<long double>(center.x) - line.start.x) * (dy / size));
    return std::isfinite(result) ? std::optional<double>(result) : std::nullopt;
}

TangencyBranch initialTangencyBranch(const SketchGeometry& first, const SketchGeometry& second) {
    const auto* line = std::get_if<Line2>(&first);
    const auto* otherLine = std::get_if<Line2>(&second);
    if (line || otherLine) {
        const auto circle = supportCircle(line ? second : first);
        return signedLineDistance(line ? *line : *otherLine, circle.center).value() < 0 ? TangencyBranch::NegativeSide : TangencyBranch::PositiveSide;
    }
    const auto a = supportCircle(first), b = supportCircle(second);
    const long double separation = std::hypot(static_cast<long double>(b.center.x) - a.center.x, static_cast<long double>(b.center.y) - a.center.y);
    const long double external = static_cast<long double>(a.radius) + b.radius;
    const long double internal = std::abs(static_cast<long double>(a.radius) - b.radius);
    if (a.radius == b.radius || std::abs(separation - external) <= std::abs(separation - internal)) {
        return TangencyBranch::External;
    }
    return a.radius > b.radius ? TangencyBranch::FirstContainsSecond : TangencyBranch::SecondContainsFirst;
}

Status validateTangency(const SketchGeometry& first, const SketchGeometry& second, std::optional<TangencyBranch> branch) {
    for (const auto* geometry : {&first, &second}) {
        if (!validateGeometry(*geometry, true)) {
            return invalid("Tangency needs finite nondegenerate supporting curves");
        }
    }
    const auto* line = std::get_if<Line2>(&first);
    const auto* otherLine = std::get_if<Line2>(&second);
    if (line || otherLine) {
        if (!signedLineDistance(line ? *line : *otherLine, supportCircle(line ? second : first).center)) {
            return invalid("Tangency needs a finite signed center-to-line distance");
        }
        if (branch && *branch != TangencyBranch::PositiveSide && *branch != TangencyBranch::NegativeSide) {
            return invalid("Line tangency needs a positive or negative side branch");
        }
    } else if (branch) {
        const auto a = supportCircle(first), b = supportCircle(second);
        if (*branch != TangencyBranch::External && *branch != TangencyBranch::FirstContainsSecond && *branch != TangencyBranch::SecondContainsFirst) {
            return invalid("Circular tangency needs an external or containment branch");
        }
        if ((*branch == TangencyBranch::FirstContainsSecond && a.radius <= b.radius) ||
            (*branch == TangencyBranch::SecondContainsFirst && b.radius <= a.radius)) {
            return invalid("The containing curve must have a strictly larger radius");
        }
    }
    return Status::success();
}

}  // namespace

// All live coordinates reside in this stable-address manager. Records contain
// only public identity, construction metadata, immutable constraint definitions,
// and private handle mappings. DCM's owned points never become public entities.
class Sketch::Impl {
    struct EntityRecord {
        du::ID handle;
        EntityKind kind;
        bool construction = false;
        std::optional<du::ID> arcRequirement = std::nullopt;

        void setConstruction(bool value) { construction = kind != EntityKind::Point && value; }
    };
    struct ConstraintRecord {
        ConstraintDefinition definition;
        std::vector<du::ID> requirements;
        std::optional<du::ID> anchor;
    };

public:
    Status addEntity(const SketchEntity& entity) {
        if (entities_.contains(entity.id)) {
            return Status::failure(ErrorCode::InvalidArgument, "Entity ID already exists");
        }
        return checkedStatus([&] {
            const auto handle = manager_.addFigure(describe(entity.geometry));
            EntityRecord record{handle, entityKind(entity.geometry)};
            record.setConstruction(entity.construction);
            try {
                // DCM represents an arc as three unconstrained points. The
                // Sketch installs its intrinsic circularity equation privately.
                if (std::holds_alternative<Arc2>(entity.geometry)) {
                    record.arcRequirement = manager_.addRequirement(du::RequirementDescriptor::arcCenterOnPerpendicular(handle));
                }
                entities_.emplace(entity.id, record);
            } catch (...) {
                manager_.removeFigure(handle, true);
                throw;
            }
        });
    }

    Status addEntities(std::span<const SketchEntity> entities) {
        for (const auto& entity : entities) {
            auto added = addEntity(entity);
            if (!added) {
                return added;
            }
        }
        return Status::success();
    }

    Status updateEntities(std::span<const SketchEntity> entities) {
        return checkedStatus([&] {
            std::vector<du::FigureUpdateDescriptor> updates;
            updates.reserve(entities.size());
            for (const auto& entity : entities) {
                const auto& record = entities_.at(entity.id);
                if (record.kind != entityKind(entity.geometry)) {
                    throw std::logic_error("Entity kind changed after validation");
                }
                const auto descriptor = describe(entity.geometry);
                du::FigureUpdateDescriptor update(record.handle, descriptor.type);
                update.coords = descriptor.coords;
                update.x = descriptor.x;
                update.y = descriptor.y;
                update.radius = descriptor.radius;
                updates.push_back(std::move(update));
            }
            // GLOBAL mode prevents numerical solving on ordinary mutations.
            // Native batching resolves fixed/coincident groups once. Input order
            // wins within unfixed groups (Start, End, Center within each curve).
            manager_.updateFigures(updates);
            for (const auto& entity : entities) {
                entities_.at(entity.id).setConstruction(entity.construction);
            }
        });
    }

    Status setConstruction(EntityId id, bool construction) {
        const auto it = entities_.find(id);
        if (it == entities_.end()) {
            return Status::failure(ErrorCode::NotFound, "Entity was not found");
        }
        it->second.setConstruction(construction);
        return Status::success();
    }

    Status clear() {
        return checkedStatus([&] {
            manager_.clear();
            constraints_.clear();
            entities_.clear();
        });
    }

    Status removeEntity(EntityId id) {
        const auto it = entities_.find(id);
        if (it == entities_.end()) {
            return Status::failure(ErrorCode::NotFound, "Entity was not found");
        }
        return checkedStatus([&] {
            for (auto constraint = constraints_.begin(); constraint != constraints_.end();) {
                const auto& refs = constraint->second.definition.refs;
                if (std::any_of(refs.begin(), refs.end(), [&](const auto& ref) { return ref.entity == id; })) {
                    removeHandles(constraint->second);
                    constraint = constraints_.erase(constraint);
                } else {
                    ++constraint;
                }
            }
            // Owned points are exclusive to this entity, so cascading here can
            // never remove another public entity. It also removes arc invariants.
            manager_.removeFigure(it->second.handle, true);
            entities_.erase(it);
        });
    }

    Status removeEntities(std::span<const EntityId> ids) {
        for (auto id : ids) {
            auto removed = removeEntity(id);
            if (!removed) {
                return removed;
            }
        }
        return Status::success();
    }

    Status addConstraint(const SketchConstraint& constraint) {
        if (constraints_.contains(constraint.id)) {
            return Status::failure(ErrorCode::InvalidArgument, "Constraint ID already exists");
        }
        return checkedStatus([&] { constraints_.emplace(constraint.id, addHandles(resolveDefinition(constraint.definition))); });
    }

    Status updateConstraint(const SketchConstraint& constraint) {
        const auto it = constraints_.find(constraint.id);
        if (it == constraints_.end()) {
            return Status::failure(ErrorCode::NotFound, "Constraint was not found");
        }
        return checkedStatus([&] {
            const auto& previous = it->second.definition;
            const auto& next = constraint.definition;
            if (previous.type == ConstraintType::Tangent && next.type == ConstraintType::Tangent && previous.refs == next.refs) {
                updateTangencyBranch(it->second, *next.tangencyBranch);
                return;
            }
            if (previous.type == next.type && previous.refs == next.refs && next.value) {
                manager_.updateRequirementParam(it->second.requirements.front(), dcmParameter(next));
                it->second.definition = next;
                return;
            }
            // DCM cannot retarget a requirement. Replace just its translated
            // records, preserving the public ID and the rest of the live model.
            auto replacement = addHandles(resolveDefinition(next));
            removeHandles(it->second);
            it->second = std::move(replacement);
        });
    }

    Status removeConstraint(ConstraintId id) {
        const auto it = constraints_.find(id);
        if (it == constraints_.end()) {
            return Status::failure(ErrorCode::NotFound, "Constraint was not found");
        }
        return checkedStatus([&] {
            removeHandles(it->second);
            constraints_.erase(it);
        });
    }

    Result<SketchEntity> entity(EntityId id) const {
        const auto it = entities_.find(id);
        if (it == entities_.end()) {
            return Result<SketchEntity>::failure(ErrorCode::NotFound, "Entity was not found");
        }
        return checked<SketchEntity>([&] { return readEntity(id, it->second); });
    }

    Result<SketchConstraint> constraint(ConstraintId id) const {
        const auto it = constraints_.find(id);
        if (it == constraints_.end()) {
            return Result<SketchConstraint>::failure(ErrorCode::NotFound, "Constraint was not found");
        }
        return Result<SketchConstraint>::success({id, it->second.definition});
    }

    Result<std::vector<SketchEntity>> entities(std::optional<EntityKind> kind = std::nullopt) const {
        return checked<std::vector<SketchEntity>>([&] {
            std::vector<SketchEntity> result;
            if (!kind) {
                result.reserve(entities_.size());
            }
            for (const auto& [id, record] : entities_) {
                if (!kind || record.kind == *kind) {
                    result.push_back(readEntity(id, record));
                }
            }
            return result;
        });
    }

    Result<std::vector<PointElement>> pointElements(PointElementScope scope) const {
        return checked<std::vector<PointElement>>([&] {
            std::vector<PointElement> result;
            for (const auto& [id, record] : entities_) {
                if (detail::includesPoints(scope, record.kind)) {
                    detail::appendPointElements(result, readEntity(id, record));
                }
            }
            return result;
        });
    }

    size_t entityCount() const { return entities_.size(); }
    size_t entityCount(EntityKind kind) const {
        return std::count_if(entities_.begin(), entities_.end(), [kind](const auto& entry) { return entry.second.kind == kind; });
    }
    size_t constraintCount() const { return constraints_.size(); }

    Result<std::vector<SketchConstraint>> constraints() const {
        return checked<std::vector<SketchConstraint>>([&] {
            std::vector<SketchConstraint> result;
            result.reserve(constraints_.size());
            for (const auto& [id, record] : constraints_) {
                result.push_back({id, record.definition});
            }
            return result;
        });
    }

    // diagnoseDetailed() can compute whole-model rank and degrees of freedom in a separate query.
    // This path reports the solve outcome and any transient target outcome.
    Result<SolveDiagnostics> solve(const SolveOptions& options) {
        return checked<SolveDiagnostics>([&] {
            SolveDiagnostics result;
            bool converged;
            if (options.pointTargets.empty()) {
                converged = manager_.solve();
            } else {
                std::vector<dcm::PointTarget> targets;
                targets.reserve(options.pointTargets.size());
                for (const auto& target : options.pointTargets) {
                    targets.push_back({pointHandle(target.point), target.position.x, target.position.y});
                }
                const auto policy = options.targetPolicy == TargetPolicy::Require ? dcm::TargetPolicy::Require : dcm::TargetPolicy::Prefer;
                const auto solved = manager_.solveWithTargets(targets, policy);
                converged = solved.converged;
                result.targetsSatisfied = solved.targetsSatisfied;
                result.usedFallback = solved.usedFallback;
            }
            result.solveStatus = converged && geometryValid() && tangenciesSatisfied() ? SolveStatus::Converged : SolveStatus::Failed;
            if (result.solveStatus == SolveStatus::Failed && result.targetsSatisfied) {
                result.targetsSatisfied = false;
            }
            return result;
        });
    }

    Result<SolveDiagnostics> dragPoints(std::span<const DragRequest> requests, DragOptions options) {
        return checked<SolveDiagnostics>([&] {
            std::vector<du::PointUpdateDescriptor> updates;
            updates.reserve(requests.size());
            for (const auto& request : requests) {
                updates.push_back({pointHandle(request.point), request.target.x, request.target.y});
            }
            // Restore ordinary edit mode even when DCM throws. updatePoints returns the native
            // drag outcome. The current status calculation below uses only tangency retries and checks.
            struct RestoreMode {
                dcm::DCMManager& manager;
                ~RestoreMode() { manager.setSolveMode(du::SolveMode::GLOBAL); }
            } restore{manager_};
            if (options.tangency == TangencyDragPolicy::SwitchLineSide) {
                prepareTangencyDrag(updates, options.sideSwitchTolerance);
            }
            manager_.setSolveMode(du::SolveMode::DRAG);
            manager_.updatePoints(updates);
            SolveDiagnostics result;

            const bool repaired = retryTangencyDrag(updates);
            result.solveStatus = repaired && tangenciesSatisfied() ? SolveStatus::Converged : SolveStatus::Failed;

            return result;
        });
    }

    Result<SolveDiagnostics> diagnose() const {
        return checked<SolveDiagnostics>([&]() {
            const auto& d = manager_.getRequirementSystem().diagnoseDetailed();
            SolveDiagnostics sd;
            sd.systemStatus = static_cast<SystemStatus>(d.status);
            sd.degreesOfFreedom = d.degreesOfFreedom;
            sd.variableCount = d.variableCount;
            sd.constraintCount = d.constraintCount;
            sd.rank = d.rank;
            return sd;
        });
    };

private:
    static du::FigureDescriptor describe(const SketchGeometry& geometry) {
        return std::visit(
            [](const auto& value) -> du::FigureDescriptor {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, Point2>) {
                    return du::FigureDescriptor::point(value.position.x, value.position.y);
                } else if constexpr (std::is_same_v<T, Line2>) {
                    return du::FigureDescriptor::line(value.start.x, value.start.y, value.end.x, value.end.y);
                } else if constexpr (std::is_same_v<T, Circle2>) {
                    return du::FigureDescriptor::circle(value.center.x, value.center.y, value.radius);
                } else if constexpr (std::is_same_v<T, Arc2>) {
                    return du::FigureDescriptor::arc(value.start.x, value.start.y, value.end.x, value.end.y, value.center.x, value.center.y);
                } else if constexpr (std::is_same_v<T, NurbsCurve2>) {
                    std::vector<double> coords;
                    coords.reserve(value.controlPoints.size() * 2);
                    for (const Point2& p : value.controlPoints) {
                        coords.push_back(p.position.x);
                        coords.push_back(p.position.y);
                    }

                    return du::FigureDescriptor::curve(
                        static_cast<unsigned>(value.degree),
                        std::move(coords),
                        value.weights,
                        value.knots,
                        false);
                }
            },
            geometry);
    }

    du::FigureDescriptor figure(du::ID handle) const {
        const auto descriptor = manager_.getFigure(handle);
        if (!descriptor) {
            throw std::logic_error("DCM figure mapping is invalid");
        }
        return *descriptor;
    }

    SketchEntity readEntity(EntityId id, const EntityRecord& record) const {
        const auto descriptor = figure(record.handle);
        const auto& c = descriptor.coords;
        SketchGeometry geometry;
        switch (descriptor.type) {
            case du::FigureType::ET_POINT2D:
                geometry = Point2{{c.at(0), c.at(1)}};
                break;
            case du::FigureType::ET_LINE:
                geometry = Line2{{c.at(0), c.at(1)}, {c.at(2), c.at(3)}};
                break;
            case du::FigureType::ET_CIRCLE:
                geometry = Circle2{{c.at(0), c.at(1)}, descriptor.radius.value()};
                break;
            case du::FigureType::ET_ARC:
                geometry = Arc2{{c.at(4), c.at(5)}, {c.at(0), c.at(1)}, {c.at(2), c.at(3)}};
                break;
            case du::FigureType::ET_CURVE2D: {
                NurbsCurve2 curve;
                curve.degree = static_cast<int>(descriptor.degree);
                curve.weights = descriptor.weights;
                curve.knots = descriptor.knots;
                curve.controlPoints.reserve(c.size() / 2);
                for (size_t i = 0; i < c.size(); i += 2) {
                    curve.controlPoints.push_back({{c.at(i), c.at(i + 1)}});
                }
                geometry = std::move(curve);
                break;
            }
            default:
                throw std::logic_error("Unknown DCM geometry kind");
        }
        return {id, geometry, record.construction};
    }

    du::ID pointHandle(const GeometryRef& ref) const {
        const auto handle = entities_.at(ref.entity).handle;
        const auto descriptor = figure(handle);
        if (descriptor.type == du::FigureType::ET_POINT2D && ref.sub == SubElement::Whole) {
            return handle;
        }
        if (descriptor.type == du::FigureType::ET_CURVE2D && ref.sub == SubElement::Control) {
            return descriptor.pointIds.at(ref.index);
        }
        if (ref.sub == SubElement::Start) {
            return descriptor.pointIds.at(0);
        }
        if (ref.sub == SubElement::End) {
            return descriptor.pointIds.at(1);
        }
        if (ref.sub == SubElement::Center) {
            return descriptor.pointIds.at(descriptor.type == du::FigureType::ET_ARC ? 2 : 0);
        }
        throw std::logic_error("Invalid point reference after validation");
    }

    Vec2 point(const GeometryRef& ref) const {
        const auto descriptor = figure(pointHandle(ref));
        return {descriptor.coords.at(0), descriptor.coords.at(1)};
    }

    Vec2 lineVector(const GeometryRef& ref) const {
        const auto descriptor = figure(entities_.at(ref.entity).handle);
        return {descriptor.coords.at(2) - descriptor.coords.at(0), descriptor.coords.at(3) - descriptor.coords.at(1)};
    }

    static double dcmParameter(const ConstraintDefinition& definition) {
        // DCM uses sketch units for distances and radians for angles.
        return definition.value.value();
    }

    void prepareTangencyDrag(const std::vector<du::PointUpdateDescriptor>& updates, double tolerance) {
        struct Probe {
            ConstraintId id;
            Line2 line;
            Vec2 center;
        };
        std::vector<Probe> probes;
        const auto lineAndCircle = [&](const ConstraintDefinition& definition) {
            const auto first = readEntity(definition.refs[0].entity, entities_.at(definition.refs[0].entity)).geometry;
            const auto second = readEntity(definition.refs[1].entity, entities_.at(definition.refs[1].entity)).geometry;
            const bool firstLine = std::holds_alternative<Line2>(first);
            return std::pair{std::get<Line2>(firstLine ? first : second), supportCircle(firstLine ? second : first)};
        };
        for (const auto& [id, record] : constraints_) {
            const auto branch = record.definition.tangencyBranch;
            if (record.definition.type == ConstraintType::Tangent && (branch == TangencyBranch::PositiveSide || branch == TangencyBranch::NegativeSide)) {
                const auto [line, circle] = lineAndCircle(record.definition);
                probes.push_back({id, line, circle.center});
            }
        }
        if (probes.empty()) {
            return;
        }
        // Project Fix/coincidence in GLOBAL mode without a numerical solve.
        // Testing the raw cursor against solved geometry would never cross a
        // saved side, and testing unprojected targets could flip fixed geometry.
        manager_.setSolveMode(du::SolveMode::GLOBAL);
        manager_.updatePoints(updates);
        for (const auto& probe : probes) {
            auto& record = constraints_.at(probe.id);
            const auto [line, circle] = lineAndCircle(record.definition);
            if (line.start == probe.line.start && line.end == probe.line.end && circle.center == probe.center) {
                continue;
            }
            const auto separation = signedLineDistance(line, circle.center);
            const double lineLength = distance(line.start, line.end);
            if (!separation || !std::isfinite(lineLength) || !(lineLength > 0)) {
                continue;
            }
            const double threshold = std::max(tolerance, 1e-9 * (1.0 + circle.radius));
            if (*separation > threshold && record.definition.tangencyBranch == TangencyBranch::NegativeSide) {
                updateTangencyBranch(record, TangencyBranch::PositiveSide);
            } else if (*separation < -threshold && record.definition.tangencyBranch == TangencyBranch::PositiveSide) {
                updateTangencyBranch(record, TangencyBranch::NegativeSide);
            }
        }
    }

    bool tangentSatisfied(const ConstraintDefinition& definition) const {
        const auto first = readEntity(definition.refs[0].entity, entities_.at(definition.refs[0].entity)).geometry;
        const auto second = readEntity(definition.refs[1].entity, entities_.at(definition.refs[1].entity)).geometry;
        for (const auto* geometry : {&first, &second}) {
            if (!validateGeometry(*geometry, true)) {
                return false;
            }
            if (const auto* arc = std::get_if<Arc2>(geometry); arc && !near(distance(arc->end, arc->center), distance(arc->start, arc->center))) {
                return false;
            }
        }
        const auto branch = definition.tangencyBranch;
        const auto* line = std::get_if<Line2>(&first);
        const auto* otherLine = std::get_if<Line2>(&second);
        if (line || otherLine) {
            const auto circle = supportCircle(line ? second : first);
            const auto separation = signedLineDistance(line ? *line : *otherLine, circle.center);
            return separation && near(*separation, branch == TangencyBranch::PositiveSide ? circle.radius : -circle.radius);
        }
        const auto a = supportCircle(first), b = supportCircle(second);
        if (branch == TangencyBranch::External) {
            return near(distance(a.center, b.center), a.radius + b.radius);
        }
        if (branch == TangencyBranch::FirstContainsSecond) {
            return a.radius > b.radius && near(distance(a.center, b.center), a.radius - b.radius);
        }
        return branch == TangencyBranch::SecondContainsFirst && b.radius > a.radius && near(distance(a.center, b.center), b.radius - a.radius);
    }

    bool tangenciesSatisfied() const {
        return std::all_of(constraints_.begin(), constraints_.end(), [&](const auto& item) {
            const auto& definition = item.second.definition;
            return definition.type != ConstraintType::Tangent || tangentSatisfied(definition);
        });
    }

    bool retryTangencyDrag(const std::vector<du::PointUpdateDescriptor>& updates) {
        std::set<dcm::ComponentID> touched;
        for (const auto& update : updates) {
            if (const auto component = manager_.getComponentForFigure(update.pointId)) {
                touched.insert(*component);
            }
        }
        std::set<dcm::ComponentID> retry;
        for (const auto& [id, record] : constraints_) {
            const auto& definition = record.definition;
            if (definition.type == ConstraintType::Tangent && !tangentSatisfied(definition)) {
                const auto component = manager_.getComponentForFigure(entities_.at(definition.refs[0].entity).handle);
                if (component && touched.contains(*component)) {
                    retry.insert(*component);
                }
            }
        }
        bool converged = true;
        for (const auto component : retry) {
            // Native DRAG can lock an infeasible center while other variables
            // remain free. Retry this component without cursor locks, so an
            // unreachable target does not stop motion through the side dead band.
            if (!manager_.solve(component)) {
                converged = false;
            }
        }
        return converged;
    }

    void resolveCurveEnds(ConstraintDefinition& definition) const {
        auto& refs = definition.refs;
        if (refs[0].sub != SubElement::Whole && refs[1].sub != SubElement::Whole) {
            return;
        }
        const auto endpoints = [&](EntityId id) {
            const auto handle = entities_.at(id).handle;
            const auto curve = figure(handle);
            const auto at = [&](double parameter) {
                const auto p = manager_.getStorage().evaluateCurve(handle, parameter);
                return Vec2{p.x(), p.y()};
            };
            return std::array{at(curve.knots.at(curve.degree)), at(curve.knots.at(curve.pointIds.size()))};
        };
        const auto a = endpoints(refs[0].entity);
        const auto b = endpoints(refs[1].entity);
        const auto allowed = [](SubElement sub, SubElement end) { return sub == SubElement::Whole || sub == end; };
        auto best = std::numeric_limits<double>::infinity();
        auto ends = refs;
        for (auto from : {SubElement::End, SubElement::Start}) {
            for (auto to : {SubElement::Start, SubElement::End}) {
                if ((refs[0].entity == refs[1].entity && from == to) || !allowed(refs[0].sub, from) || !allowed(refs[1].sub, to)) {
                    continue;
                }
                const double gap = distance(a[from == SubElement::End], b[to == SubElement::End]);
                if (gap < best) {
                    best = gap;
                    ends[0].sub = from;
                    ends[1].sub = to;
                }
            }
        }
        refs = std::move(ends);
    }

    ConstraintDefinition resolveDefinition(ConstraintDefinition definition) const {
        if (definition.type == ConstraintType::CurveG2) {
            resolveCurveEnds(definition);
        }
        if (definition.type == ConstraintType::Tangent && !definition.tangencyBranch) {
            const auto first = readEntity(definition.refs[0].entity, entities_.at(definition.refs[0].entity)).geometry;
            const auto second = readEntity(definition.refs[1].entity, entities_.at(definition.refs[1].entity)).geometry;
            definition.tangencyBranch = initialTangencyBranch(first, second);
        }
        return definition;
    }

    void updateTangencyBranch(ConstraintRecord& record, TangencyBranch branch) {
        const auto& refs = record.definition.refs;
        if (entities_.at(refs[0].entity).kind == EntityKind::Line || entities_.at(refs[1].entity).kind == EntityKind::Line) {
            manager_.updateLineCircleTangencySide(record.requirements.front(),
                                                  branch == TangencyBranch::PositiveSide ? du::TangencySide::POSITIVE : du::TangencySide::NEGATIVE);
        } else {
            const auto kind = branch == TangencyBranch::External              ? du::CircleTangencyKind::EXTERNAL
                              : branch == TangencyBranch::FirstContainsSecond ? du::CircleTangencyKind::FIRST_CONTAINS_SECOND
                                                                              : du::CircleTangencyKind::SECOND_CONTAINS_FIRST;
            manager_.updateCircleCircleTangencyKind(record.requirements.front(), kind);
        }
        record.definition.tangencyBranch = branch;
    }

    ConstraintRecord addHandles(const ConstraintDefinition& definition) {
        ConstraintRecord record{definition, {}, std::nullopt};

        const auto whole = [&](size_t index) {
            return entities_.at(definition.refs.at(index).entity).handle;
        };

        const auto pointAt = [&](size_t index) {
            return pointHandle(definition.refs.at(index));
        };

        const auto add = [&](const du::RequirementDescriptor& descriptor) {
            record.requirements.push_back(manager_.addRequirement(descriptor));
        };

        try {
            switch (definition.type) {
                case ConstraintType::CurveG2: {
                    const auto end = [&](size_t i) { return definition.refs[i].sub == SubElement::Start ? du::CurveEnd::START : du::CurveEnd::END; };
                    add(du::RequirementDescriptor::curveG2(whole(0), whole(1), end(0), end(1)));
                    break;
                }
                case ConstraintType::Coincident: {
                    auto kind1 = entities_.at(definition.refs[0].entity).kind;
                    auto id1 = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt1 = definition.refs[0].sub;

                    auto kind2 = entities_.at(definition.refs[1].entity).kind;
                    auto id2 = entities_.at(definition.refs[1].entity).handle;
                    auto type_subEt2 = definition.refs[1].sub;

                    if (kind1 == EntityKind::Nurbs && type_subEt1 == SubElement::Whole) {
                        add(du::RequirementDescriptor::pointOnCurve(pointAt(1), id1));
                        break;
                    }
                    if (kind2 == EntityKind::Nurbs && type_subEt2 == SubElement::Whole) {
                        add(du::RequirementDescriptor::pointOnCurve(pointAt(0), id2));
                        break;
                    }
                    if (type_subEt1 == SubElement::Whole && type_subEt2 == SubElement::Whole &&
                        kind1 != EntityKind::Point && kind2 != EntityKind::Point) {
                        const bool lineFirst = kind1 == EntityKind::Line;
                        const auto line = lineFirst ? id1 : id2;
                        const auto curve = lineFirst ? id2 : id1;
                        add((lineFirst ? kind2 : kind1) == EntityKind::Arc ? du::RequirementDescriptor::lineOnArc(line, curve)
                                                                          : du::RequirementDescriptor::lineOnCircle(line, curve));
                        break;
                    }

                    if (type_subEt1 != SubElement::Whole) {
                        if (type_subEt2 != SubElement::Whole) {
                            add(du::RequirementDescriptor::pointOnPoint(pointAt(0), pointAt(1)));
                        } else {
                            if (kind2 == EntityKind::Point) {
                                add(du::RequirementDescriptor::pointOnPoint(pointAt(0), id2));
                            } else if (kind2 == EntityKind::Line) {
                                add(du::RequirementDescriptor::pointOnLine(pointAt(0), id2));
                            } else if (kind2 == EntityKind::Circle) {
                                add(du::RequirementDescriptor::pointOnCircle(pointAt(0), id2));
                            } else if (kind2 == EntityKind::Arc) {
                                add(du::RequirementDescriptor::pointOnArc(pointAt(0), id2));
                            }
                        }
                    } else {
                        if (type_subEt2 != SubElement::Whole) {
                            if (kind1 == EntityKind::Point) {
                                add(du::RequirementDescriptor::pointOnPoint(pointAt(1), id1));
                            } else if (kind1 == EntityKind::Line) {
                                add(du::RequirementDescriptor::pointOnLine(pointAt(1), id1));
                            } else if (kind1 == EntityKind::Circle) {
                                add(du::RequirementDescriptor::pointOnCircle(pointAt(1), id1));
                            } else if (kind1 == EntityKind::Arc) {
                                add(du::RequirementDescriptor::pointOnArc(pointAt(1), id1));
                            }
                        } else {
                            if (kind1 == EntityKind::Point) {
                                if (kind2 == EntityKind::Point) {
                                    add(du::RequirementDescriptor::pointOnPoint(id1, id2));
                                } else if (kind2 == EntityKind::Line) {
                                    add(du::RequirementDescriptor::pointOnLine(id1, id2));
                                } else if (kind2 == EntityKind::Circle) {
                                    add(du::RequirementDescriptor::pointOnCircle(id1, id2));
                                } else if (kind2 == EntityKind::Arc) {
                                    add(du::RequirementDescriptor::pointOnArc(id1, id2));
                                }
                            } else if (kind1 == EntityKind::Line && kind2 == EntityKind::Point) {
                                add(du::RequirementDescriptor::pointOnLine(id2, id1));
                            } else if (kind1 == EntityKind::Circle && kind2 == EntityKind::Point) {
                                add(du::RequirementDescriptor::pointOnCircle(id2, id1));
                            } else if (kind1 == EntityKind::Arc && kind2 == EntityKind::Point) {
                                add(du::RequirementDescriptor::pointOnArc(id2, id1));
                            }
                        }
                    }

                    break;
                }
                case ConstraintType::Horizontal:
                    add(definition.refs.size() == 1 ? du::RequirementDescriptor::horizontal(whole(0))
                                                    : du::RequirementDescriptor::pointPointHorizontal(pointAt(0), pointAt(1)));
                    break;
                case ConstraintType::Vertical:
                    add(definition.refs.size() == 1 ? du::RequirementDescriptor::vertical(whole(0))
                                                    : du::RequirementDescriptor::pointPointVertical(pointAt(0), pointAt(1)));
                    break;
                case ConstraintType::Parallel:
                    add(du::RequirementDescriptor::lineLineParallel(whole(0), whole(1)));
                    break;
                case ConstraintType::Perpendicular: {
                    const size_t i = entities_.at(definition.refs[0].entity).kind == EntityKind::Line ? 1 : 0;
                    const auto kind = entities_.at(definition.refs[i].entity).kind;
                    if (kind == EntityKind::Arc) {
                        add(du::RequirementDescriptor::normalToArc(whole(1 - i), whole(i)));
                    } else if (kind == EntityKind::Circle) {
                        add(du::RequirementDescriptor::normalToCircle(whole(1 - i), whole(i)));
                    } else {
                        add(du::RequirementDescriptor::lineLinePerpendicular(whole(0), whole(1)));
                    }
                    break;
                }
                case ConstraintType::Tangent: {
                    const auto branch = definition.tangencyBranch.value();
                    const bool firstLine = entities_.at(definition.refs[0].entity).kind == EntityKind::Line;
                    const bool secondLine = entities_.at(definition.refs[1].entity).kind == EntityKind::Line;
                    if (firstLine || secondLine) {
                        const auto side = branch == TangencyBranch::PositiveSide ? du::TangencySide::POSITIVE : du::TangencySide::NEGATIVE;
                        add(du::RequirementDescriptor::lineCircleTangent(whole(firstLine ? 0 : 1), whole(firstLine ? 1 : 0), side));
                    } else {
                        const auto kind = branch == TangencyBranch::External              ? du::CircleTangencyKind::EXTERNAL
                                          : branch == TangencyBranch::FirstContainsSecond ? du::CircleTangencyKind::FIRST_CONTAINS_SECOND
                                                                                          : du::CircleTangencyKind::SECOND_CONTAINS_FIRST;
                        add(du::RequirementDescriptor::circleCircleTangent(whole(0), whole(1), kind));
                    }
                    break;
                }
                case ConstraintType::Distance: {
                    auto kind1 = entities_.at(definition.refs[0].entity).kind;
                    auto id1 = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt1 = definition.refs[0].sub;

                    auto kind2 = entities_.at(definition.refs[1].entity).kind;
                    auto id2 = entities_.at(definition.refs[1].entity).handle;
                    auto type_subEt2 = definition.refs[1].sub;

                    double dist = dcmParameter(definition);
                    const bool firstCircular = type_subEt1 == SubElement::Whole && (kind1 == EntityKind::Circle || kind1 == EntityKind::Arc);
                    const bool secondCircular = type_subEt2 == SubElement::Whole && (kind2 == EntityKind::Circle || kind2 == EntityKind::Arc);
                    if (firstCircular || secondCircular) {
                        const size_t other = firstCircular ? 1 : 0;
                        const auto curve = firstCircular ? id1 : id2;
                        const bool arc = (firstCircular ? kind1 : kind2) == EntityKind::Arc;
                        if ((firstCircular ? kind2 : kind1) == EntityKind::Line && definition.refs[other].sub == SubElement::Whole) {
                            add(arc ? du::RequirementDescriptor::lineArcDist(whole(other), curve, dist)
                                    : du::RequirementDescriptor::lineCircleDist(whole(other), curve, dist));
                        } else {
                            add(arc ? du::RequirementDescriptor::pointArcDist(pointAt(other), curve, dist)
                                    : du::RequirementDescriptor::pointCircleDist(pointAt(other), curve, dist));
                        }
                        break;
                    }


                    if (type_subEt1 != SubElement::Whole) {
                        if (type_subEt2 != SubElement::Whole) {
                            add(du::RequirementDescriptor::pointPointDist(pointAt(0), pointAt(1), dist));
                        } else if (kind2 == EntityKind::Point) {
                            add(du::RequirementDescriptor::pointPointDist(pointAt(0), whole(1), dist));
                        } else if (kind2 == EntityKind::Line) {
                            add(du::RequirementDescriptor::pointLineDist(pointAt(0), whole(1), dist));
                        } else {
                            throw std::logic_error("Unsupported constraint passed DCM preflight");
                        }
                    } else if (type_subEt2 != SubElement::Whole) {
                        if (kind1 == EntityKind::Point) {
                            add(du::RequirementDescriptor::pointPointDist(whole(0), pointAt(1), dist));
                        } else if (kind1 == EntityKind::Line) {
                            add(du::RequirementDescriptor::pointLineDist(pointAt(1), whole(0), dist));
                        } else {
                            throw std::logic_error("Unsupported constraint passed DCM preflight");
                        }
                    } else if (kind1 == EntityKind::Point && kind2 == EntityKind::Line) {
                        add(du::RequirementDescriptor::pointLineDist(whole(0), whole(1), dist));
                    } else if (kind1 == EntityKind::Line && kind2 == EntityKind::Point) {
                        add(du::RequirementDescriptor::pointLineDist(whole(1), whole(0), dist));
                    } else if (kind1 == EntityKind::Point && kind2 == EntityKind::Point) {
                        add(du::RequirementDescriptor::pointPointDist(whole(0), whole(1), dist));
                    } else {
                        throw std::logic_error("Unsupported constraint passed DCM preflight");
                    }
                    break;
                }
                case ConstraintType::HorizontalDistance:
                    add(du::RequirementDescriptor::pointPointHorizontalDist(pointAt(0), pointAt(1), *definition.value));
                    break;
                case ConstraintType::VerticalDistance:
                    add(du::RequirementDescriptor::pointPointVerticalDist(pointAt(0), pointAt(1), *definition.value));
                    break;
                case ConstraintType::Length: {
                    // TODO Arc length and Nurbs length
                    const auto descriptor = figure(whole(0));
                    add(du::RequirementDescriptor::pointPointDist(descriptor.pointIds.at(0), descriptor.pointIds.at(1), dcmParameter(definition)));
                    break;
                }
                case ConstraintType::Radius: {
                    auto kind = entities_.at(definition.refs[0].entity).kind;
                    auto id = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt = definition.refs[0].sub;
                    double r = dcmParameter(definition);

                    if (kind == EntityKind::Circle) {
                        add(du::RequirementDescriptor::circleRadius(id, r));
                    } else if (kind == EntityKind::Arc) {
                        add(du::RequirementDescriptor::arcRadius(id, r));
                    }

                    break;
                }
                case ConstraintType::Diameter: {
                    auto kind1 = entities_.at(definition.refs[0].entity).kind;
                    auto id1 = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt1 = definition.refs[0].sub;
                    break;
                }
                case ConstraintType::Angle:
                    if (definition.refs.size() == 1) {
                        add(du::RequirementDescriptor::arcAngle(whole(0), dcmParameter(definition)));
                    } else {
                        add(du::RequirementDescriptor::lineLineAngle(whole(0), whole(1), dcmParameter(definition)));
                    }
                    break;
                case ConstraintType::Equal: {
                    const auto handle1 = entities_.at(definition.refs[0].entity).handle;
                    const auto descriptor1 = figure(handle1);
                    const auto handle2 = entities_.at(definition.refs[1].entity).handle;
                    const auto descriptor2 = figure(handle2);

                    if (descriptor1.type == du::FigureType::ET_LINE && descriptor2.type == du::FigureType::ET_LINE) {
                        add(du::RequirementDescriptor::equalLength(whole(0), whole(1)));
                    } else if (descriptor1.type == du::FigureType::ET_CIRCLE && descriptor2.type == du::FigureType::ET_CIRCLE) {
                        add(du::RequirementDescriptor::equalRadius(whole(0), whole(1)));
                    } else if (descriptor1.type == du::FigureType::ET_ARC && descriptor2.type == du::FigureType::ET_ARC) {
                        add(du::RequirementDescriptor::equalArcRadius(whole(0), whole(1)));
                    } else {
                        const bool circleFirst = descriptor1.type == du::FigureType::ET_CIRCLE;
                        add(du::RequirementDescriptor::equalCircleArcRadius(whole(circleFirst ? 0 : 1), whole(circleFirst ? 1 : 0)));
                    }
                    break;
                }
                case ConstraintType::Fix: {
                    auto kind = entities_.at(definition.refs[0].entity).kind;
                    auto id = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt = definition.refs[0].sub;

                    if (kind == EntityKind::Point || (type_subEt != SubElement::Whole)) {
                        add(du::RequirementDescriptor::fixPoint(pointAt(0)));
                    } else if (kind == EntityKind::Line) {
                        add(du::RequirementDescriptor::fixLine(whole(0)));
                    } else if (kind == EntityKind::Circle) {
                        add(du::RequirementDescriptor::fixCircle(whole(0)));
                    } else if (kind == EntityKind::Arc) {
                        add(du::RequirementDescriptor::fixArc(whole(0)));
                    } else if (kind == EntityKind::Nurbs) {
                        const auto curve = figure(id);
                        for (const auto control : curve.pointIds) {
                            add(du::RequirementDescriptor::fixPoint(control));
                        }
                    }
                    break;
                }
                case ConstraintType::Symmetric: {
                    std::array<EntityKind, 3> kinds;
                    for (size_t i = 0; i < kinds.size(); ++i) {
                        const auto ref = definition.refs[i];
                        kinds[i] = ref.sub == SubElement::Whole ? entities_.at(ref.entity).kind : EntityKind::Point;
                    }
                    const auto axis = symmetryAxis(kinds).value();
                    const size_t i = (axis + 1) % 3, j = (axis + 2) % 3;
                    const bool lineAxis = kinds[axis] == EntityKind::Line;
                    const auto mirror = [&](du::ID p, du::ID q) {
                        add(lineAxis ? du::RequirementDescriptor::symmetricAboutLine(p, q, whole(axis))
                                     : du::RequirementDescriptor::symmetricAboutPoint(p, q, pointAt(axis)));
                    };
                    if (kinds[i] == EntityKind::Point) {
                        mirror(pointAt(i), pointAt(j));
                        break;
                    }
                    const auto mirrorParts = [&](SubElement a, SubElement b) {
                        mirror(pointHandle({definition.refs[i].entity, a}), pointHandle({definition.refs[j].entity, b}));
                    };
                    if (kinds[i] == EntityKind::Circle || kinds[i] == EntityKind::Arc) {
                        mirrorParts(SubElement::Center, SubElement::Center);
                    }
                    if (kinds[i] == EntityKind::Circle) {
                        add(du::RequirementDescriptor::equalRadius(whole(i), whole(j)));
                    } else {
                        // Reflection reverses the counterclockwise sweep of an arc.
                        const bool reverse = kinds[i] == EntityKind::Arc && lineAxis;
                        mirrorParts(SubElement::Start, reverse ? SubElement::End : SubElement::Start);
                        mirrorParts(SubElement::End, reverse ? SubElement::Start : SubElement::End);
                    }
                    break;
                }
                case ConstraintType::Concentric: {
                    const auto first = pointHandle({definition.refs[0].entity, SubElement::Center});
                    const auto second = pointHandle({definition.refs[1].entity, SubElement::Center});
                    add(du::RequirementDescriptor::pointOnPoint(first, second));
                    break;
                }
                case ConstraintType::Midpoint: {
                    auto kind1 = entities_.at(definition.refs[0].entity).kind;
                    auto id1 = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt1 = definition.refs[0].sub;

                    auto kind2 = entities_.at(definition.refs[1].entity).kind;
                    auto id2 = entities_.at(definition.refs[1].entity).handle;
                    auto type_subEt2 = definition.refs[1].sub;

                    if (type_subEt1 == SubElement::Whole && type_subEt2 == SubElement::Whole) {
                        if (kind1 == EntityKind::Arc && kind2 == EntityKind::Arc) {
                            add(du::RequirementDescriptor::arcArcMidpoint(id1, id2));
                            break;
                        }
                        if ((kind1 == EntityKind::Line && kind2 == EntityKind::Arc) || (kind1 == EntityKind::Arc && kind2 == EntityKind::Line)) {
                            const bool lineFirst = kind1 == EntityKind::Line;
                            add(du::RequirementDescriptor::lineArcMidpoint(lineFirst ? id1 : id2, lineFirst ? id2 : id1));
                            break;
                        }
                    }
                    if ((kind1 == EntityKind::Line && type_subEt1 == SubElement::Whole) &&
                        (kind2 == EntityKind::Line && type_subEt2 == SubElement::Whole)) {
                        add(du::RequirementDescriptor::lineLineMidpoint(whole(0), whole(1)));
                    } else if (kind1 == EntityKind::Point || type_subEt1 != SubElement::Whole) {
                        if (kind2 == EntityKind::Line) {
                            add(du::RequirementDescriptor::pointAtMidpoint(pointAt(0), whole(1)));
                        } else if (kind2 == EntityKind::Arc) {
                            add(du::RequirementDescriptor::pointAtArcMidpoint(pointAt(0), whole(1)));
                        }
                    } else if (kind1 == EntityKind::Line) {
                        if (kind2 == EntityKind::Point || type_subEt2 != SubElement::Whole) {
                            add(du::RequirementDescriptor::pointAtMidpoint(pointAt(1), whole(0)));
                        }
                    } else if (kind1 == EntityKind::Arc) {
                        if (kind2 == EntityKind::Point || type_subEt2 != SubElement::Whole) {
                            add(du::RequirementDescriptor::pointAtArcMidpoint(pointAt(1), whole(0)));
                        }
                    }
                    break;
                }
                case ConstraintType::Collinear: {
                    auto kind1 = entities_.at(definition.refs[0].entity).kind;
                    auto id1 = entities_.at(definition.refs[0].entity).handle;
                    auto type_subEt1 = definition.refs[0].sub;

                    auto kind2 = entities_.at(definition.refs[1].entity).kind;
                    auto id2 = entities_.at(definition.refs[1].entity).handle;
                    auto type_subEt2 = definition.refs[1].sub;

                    if (kind1 == EntityKind::Line && kind2 == EntityKind::Line) {
                        add(du::RequirementDescriptor::lineLineParallel(whole(0), whole(1)));
                        add(du::RequirementDescriptor::pointOnLine(
                            pointHandle({definition.refs[1].entity, SubElement::Start}), whole(0)));
                    }
                    break;
                }
                default:
                    throw std::logic_error("Unsupported constraint passed DCM preflight");
            }
        } catch (...) {
            removeHandles(record);
            throw;
        }
        return record;
    }

    void removeHandles(const ConstraintRecord& record) {
        // Remove coincidence before destroying a fixed anchor; otherwise DCM's
        // cascade could invalidate a still-live translated requirement.
        for (auto it = record.requirements.rbegin(); it != record.requirements.rend(); ++it) {
            manager_.removeRequirement(*it);
        }
        if (record.anchor) {
            manager_.removeFigure(*record.anchor, true);
        }
    }

    bool geometryValid() const {
        for (const auto& [id, record] : entities_) {
            const auto geometry = readEntity(id, record).geometry;
            const bool valid = std::visit(
                [](const auto& value) {
                    const auto finite = [](Vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); };
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, Point2>) {
                        return finite(value.position);
                    } else if constexpr (std::is_same_v<T, Line2>) {
                        const double size = length(subtract(value.end, value.start));
                        return finite(value.start) && finite(value.end) && std::isfinite(size) && size > 0;
                    } else if constexpr (std::is_same_v<T, Circle2>) {
                        return finite(value.center) && std::isfinite(value.radius) && value.radius > 0;
                    } else if constexpr (std::is_same_v<T, Arc2>) {
                        const double radius = length(subtract(value.start, value.center));
                        return finite(value.center) && finite(value.start) && finite(value.end) && radius > 0 && length(subtract(value.start, value.end)) > 0 &&
                               near(length(subtract(value.end, value.center)), radius);
                    } else {
                        return true; // TODO
                    }
                },
                geometry);
            if (!valid) {
                return false;
            }
        }
        return true;
    }

    bool constraintsSatisfied() const {
        // DCM can return true with no free variables even when constraints
        // conflict. These read-only checks also reject invalid solver iterates
        // and do not copy or synchronize a second live geometric model.
        if (!geometryValid()) {
            return false;
        }
        for (const auto& [id, record] : constraints_) {
            const auto& definition = record.definition;
            const auto& refs = definition.refs;
            switch (definition.type) {
                case ConstraintType::Coincident:
                    if (!near(length(subtract(point(refs[0]), point(refs[1]))), 0)) {
                        return false;
                    }
                    break;
                case ConstraintType::Tangent:
                    if (!tangentSatisfied(definition)) {
                        return false;
                    }
                    break;
                case ConstraintType::Concentric:
                    if (!near(length(subtract(point({refs[0].entity, SubElement::Center}), point({refs[1].entity, SubElement::Center}))), 0)) {
                        return false;
                    }
                    break;
                case ConstraintType::Midpoint: {
                    const auto start = point({refs[1].entity, SubElement::Start});
                    const auto end = point({refs[1].entity, SubElement::End});
                    const Vec2 midpoint{std::midpoint(start.x, end.x), std::midpoint(start.y, end.y)};
                    if (!near(length(subtract(point(refs[0]), midpoint)), 0)) {
                        return false;
                    }
                    break;
                }
                case ConstraintType::Distance:
                    if (!near(length(subtract(point(refs[0]), point(refs[1]))), *definition.value)) {
                        return false;
                    }
                    break;
                case ConstraintType::HorizontalDistance:
                case ConstraintType::VerticalDistance: {
                    const auto delta = subtract(point(refs[1]), point(refs[0]));
                    const double component = definition.type == ConstraintType::HorizontalDistance ? delta.x : delta.y;
                    if (!near(component, *definition.value)) {
                        return false;
                    }
                    break;
                }
                case ConstraintType::Symmetric: {
                    const auto first = point(refs[0]);
                    const auto second = point(refs[1]);
                    const Vec2 midpoint{std::midpoint(first.x, second.x), std::midpoint(first.y, second.y)};
                    if (entities_.at(refs[2].entity).kind == EntityKind::Line && refs[2].sub == SubElement::Whole) {
                        const auto axis = figure(entities_.at(refs[2].entity).handle);
                        const auto direction = lineVector(refs[2]);
                        const double axisLength = length(direction);
                        if (!(axisLength > 0) || !std::isfinite(axisLength)) {
                            return false;
                        }
                        const Vec2 unit{direction.x / axisLength, direction.y / axisLength};
                        const auto delta = subtract(second, first);
                        const auto offset = subtract(midpoint, {axis.coords.at(0), axis.coords.at(1)});
                        if (!near(delta.x * unit.x + delta.y * unit.y, 0) || !near(offset.x * unit.y - offset.y * unit.x, 0)) {
                            return false;
                        }
                    } else if (!near(length(subtract(midpoint, point(refs[2]))), 0)) {
                        return false;
                    }
                    break;
                }
                case ConstraintType::Fix:
                    if (!near(length(subtract(point(refs[0]), *definition.fixedPosition)), 0)) {
                        return false;
                    }
                    break;
                case ConstraintType::Horizontal:
                case ConstraintType::Vertical: {
                    // Normalize orientation residuals: shrinking a line toward
                    // zero must not satisfy contradictory H/V constraints.
                    const auto direction = lineVector(refs[0]);
                    const double component = definition.type == ConstraintType::Horizontal ? direction.y : direction.x;
                    if (!near(component / length(direction), 0)) {
                        return false;
                    }
                    break;
                }
                case ConstraintType::Length:
                    if (!near(length(lineVector(refs[0])), *definition.value)) {
                        return false;
                    }
                    break;
                case ConstraintType::Parallel:
                case ConstraintType::Perpendicular:
                case ConstraintType::Angle: {
                    const auto a = lineVector(refs[0]);
                    const auto b = lineVector(refs[1]);
                    const double scale = length(a) * length(b);
                    if (!(scale > 0) || !std::isfinite(scale)) {
                        return false;
                    }
                    const double dot = (a.x * b.x + a.y * b.y) / scale;
                    if (definition.type == ConstraintType::Parallel && !near((a.x * b.y - a.y * b.x) / scale, 0)) {
                        return false;
                    }
                    if (definition.type == ConstraintType::Perpendicular && !near(dot, 0)) {
                        return false;
                    }
                    if (definition.type == ConstraintType::Angle && !near(std::acos(std::clamp(dot, -1.0, 1.0)), *definition.value)) {
                        return false;
                    }
                    break;
                }
                default:
                    return false;
            }
        }
        return true;
    }

    dcm::DCMManager manager_;
    std::map<EntityId, EntityRecord> entities_;
    std::map<ConstraintId, ConstraintRecord> constraints_;
};







// -------------------------------------------------------------------------------------------------------------------------------







Sketch::Sketch() : impl_(std::make_unique<Impl>()) {}
Sketch::~Sketch() = default;

Result<EntityId> Sketch::addEntity(const SketchGeometry& geometry, bool construction) {
    const EntityCreation input{geometry, construction};
    auto result = addEntities(std::span(&input, 1));
    if (!result) {
        return Result<EntityId>::failure(result.error().code, result.error().message);
    }
    return Result<EntityId>::success(result.value().front());
}

Status Sketch::updateEntity(EntityId id, const SketchGeometry& geometry, std::optional<bool> construction) {
    const EntityUpdate input{id, geometry, construction};
    return updateEntities(std::span(&input, 1));
}

Status Sketch::updatePoint(EntityId id, Point2 point) {
    const EntityUpdate input{id, point};
    return updateEntities(std::span(&input, 1));
}

Status Sketch::updateLine(EntityId id, Line2 line) {
    const EntityUpdate input{id, line};
    return updateEntities(std::span(&input, 1));
}

Status Sketch::updateCircle(EntityId id, Circle2 circle) {
    const EntityUpdate input{id, circle};
    return updateEntities(std::span(&input, 1));
}

Status Sketch::updateArc(EntityId id, Arc2 arc) {
    const EntityUpdate input{id, arc};
    return updateEntities(std::span(&input, 1));
}

Status Sketch::updateCircleRadius(EntityId id, double radius) {
    auto result = entity(id);
    if (!result) {
        return Status::failure(result.error().code, result.error().message);
    }

    auto* circle = std::get_if<Circle2>(&result.value().geometry);
    if (!circle) {
        return Status::failure(ErrorCode::InvalidArgument, "Entity is not a circle");
    }

    circle->radius = radius;
    return updateEntity(id, *circle);
}

Status Sketch::moveEntities(std::span<const EntityId> ids, Vec2 offset) {
    if (ids.empty()) {
        return Status::success();
    }
    if (!finite(offset)) {
        return invalid("Movement offset must be finite");
    }
    const auto translate = [offset](Vec2& p) {
        p.x += offset.x;
        p.y += offset.y;
    };
    std::vector<EntityUpdate> updates;
    updates.reserve(ids.size());
    for (auto id : ids) {
        auto current = entity(id);
        if (!current) {
            return Status::failure(current.error().code, current.error().message);
        }
        auto geometry = std::move(current.value().geometry);
        std::visit(
            [&translate](auto& g) {
                using T = std::decay_t<decltype(g)>;
                if constexpr (std::is_same_v<T, Point2>) {
                    translate(g.position);
                } else if constexpr (std::is_same_v<T, Line2>) {
                    translate(g.start);
                    translate(g.end);
                } else if constexpr (std::is_same_v<T, Circle2>) {
                    translate(g.center);
                } else if constexpr (std::is_same_v<T, Arc2>) {
                    translate(g.center);
                    translate(g.start);
                    translate(g.end);
                }
            },
            geometry);
        updates.push_back({id, std::move(geometry), std::nullopt});
    }
    return updateEntities(updates);
}

Status Sketch::setConstruction(EntityId id, bool construction) {
    if (id.get() <= 0) {
        return invalid("Entity ID must be positive");
    }
    return impl_->setConstruction(id, construction);
}

Status Sketch::removeEntity(EntityId id) { return removeEntities(std::span(&id, 1)); }

Result<std::vector<EntityId>> Sketch::addEntities(std::span<const EntityCreation> input) {
    using Added = Result<std::vector<EntityId>>;
    if (input.empty()) {
        return Added::success({});
    }
    for (const auto& item : input) {
        auto valid = validateGeometry(item.geometry);
        if (!valid) {
            return Added::failure(valid.error().code, valid.error().message);
        }
    }
    const auto remaining = std::numeric_limits<int64_t>::max() - entityIds_.getLast().get();
    if (input.size() > static_cast<uint64_t>(remaining)) {
        return Added::failure(ErrorCode::BackendFailure, "Entity ID space exhausted");
    }
    std::vector<EntityId> ids;
    std::vector<SketchEntity> records;
    ids.reserve(input.size());
    records.reserve(input.size());
    for (const auto& item : input) {
        const EntityId id(entityIds_.generate().get());
        ids.push_back(id);
        records.push_back({id, item.geometry, item.construction});
    }
    auto added = impl_->addEntities(records);
    if (!added) {
        return Added::failure(added.error().code, added.error().message);
    }
    return Added::success(std::move(ids));
}

Status Sketch::updateEntities(std::span<const EntityUpdate> input) {
    if (input.empty()) {
        return Status::success();
    }
    std::set<EntityId> targets;
    std::vector<SketchEntity> records;
    records.reserve(input.size());
    for (const auto& item : input) {
        if (!targets.insert(item.id).second) {
            return invalid("Duplicate update target ID");
        }
        auto valid = validateGeometry(item.geometry);
        if (!valid) {
            return valid;
        }
        auto current = entity(item.id);
        if (!current) {
            return Status::failure(current.error().code, current.error().message);
        }
        if (entityKind(current.value().geometry) != entityKind(item.geometry)) {
            return invalid("An update cannot change entity kind");
        }
        records.push_back({item.id, item.geometry, item.construction.value_or(current.value().construction)});
    }
    return impl_->updateEntities(records);
}

Status Sketch::removeEntities(std::span<const EntityId> ids) {
    if (ids.empty()) {
        return Status::success();
    }
    std::set<EntityId> targets;
    for (auto id : ids) {
        if (!targets.insert(id).second) {
            return invalid("Duplicate removal target ID");
        }
        auto current = entity(id);
        if (!current) {
            return Status::failure(current.error().code, current.error().message);
        }
    }
    return impl_->removeEntities(ids);
}

Status Sketch::clear() {
    return impl_->clear();
}

Status Sketch::validateConstraint(const ConstraintDefinition& definition) const {
    const auto type = definition.type;

    size_t count = 0;
    bool dimensional = false;
    switch (type) {
        case ConstraintType::CurveG2:
        case ConstraintType::Coincident:
        case ConstraintType::Parallel:
        case ConstraintType::Perpendicular:
        case ConstraintType::Tangent:
        case ConstraintType::Equal:
        case ConstraintType::Concentric:
        case ConstraintType::Midpoint:
        case ConstraintType::Collinear:
            count = 2;
            break;
        case ConstraintType::Horizontal:
        case ConstraintType::Vertical:
            count = definition.refs.size() == 2 ? 2 : 1;
            break;
        case ConstraintType::Fix:
            count = 1;
            break;
        case ConstraintType::Symmetric:
            count = 3;
            break;
        case ConstraintType::Distance:
        case ConstraintType::HorizontalDistance:
        case ConstraintType::VerticalDistance:
            count = 2;
            dimensional = true;
            break;
        case ConstraintType::Angle:
            count = definition.refs.size() == 1 ? 1 : 2;
            dimensional = true;
            break;
        case ConstraintType::Length:
        case ConstraintType::Radius:
        case ConstraintType::Diameter:
            count = 1;
            dimensional = true;
            break;
        default:
            return invalid("Unknown constraint type");
    }

    if (definition.refs.size() != count) {
        return invalid("Wrong number of constraint references");
    }
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = i + 1; j < count; ++j) {
            if (definition.refs[i] == definition.refs[j]) {
                return invalid("A constraint needs distinct references");
            }
        }
    }
    if (definition.value.has_value() != dimensional) {
        return invalid("Unexpected or missing dimension value");
    }
    if (dimensional) {
        const double v = *definition.value;
        if (!std::isfinite(v) || (type != ConstraintType::Distance && v < 0)) {
            return invalid("Dimensions must be finite and nonnegative");
        }
        if (type != ConstraintType::Distance &&
            type != ConstraintType::HorizontalDistance &&
            type != ConstraintType::VerticalDistance &&
            type != ConstraintType::Angle &&
            v == 0) {
            return invalid("This dimension must be positive");
        }
    }
    // if (definition.fixedPosition.has_value() != (type == ConstraintType::Fix)) {
    //     return invalid("Only Fix requires a fixed position");
    // }
    if (type == ConstraintType::Symmetric && definition.fixedPosition) {
        return invalid("Symmetric does not take a fixed position");
    }
    if (type == ConstraintType::Concentric && definition.fixedPosition) {
        return invalid("Concentric does not take a fixed position");
    }
    if (type == ConstraintType::Midpoint && definition.fixedPosition) {
        return invalid("Midpoint does not take a fixed position");
    }
    if (type == ConstraintType::Tangent && definition.fixedPosition) {
        return invalid("Tangent does not take a fixed position");
    }
    if (type != ConstraintType::Tangent && definition.tangencyBranch) {
        return invalid("Only Tangent takes a tangency branch");
    }
    if (definition.fixedPosition && !finite(*definition.fixedPosition)) {
        return invalid("Fixed position must be finite");
    }

    std::array<bool, 3> points{};
    std::array<bool, 3> lines{};
    std::array<bool, 3> circles{};
    std::array<EntityKind, 3> kinds{};
    std::array<SketchGeometry, 3> geometries;
    for (size_t i = 0; i < count; ++i) {
        const auto& ref = definition.refs[i];
        auto target = entity(ref.entity);
        if (!target) {
            return Status::failure(target.error().code, target.error().message);
        }
        const auto kind = entityKind(target.value().geometry);
        if (type == ConstraintType::CurveG2) {
            if (kind != EntityKind::Nurbs || ref.index != 0 ||
                (ref.sub != SubElement::Whole && ref.sub != SubElement::Start && ref.sub != SubElement::End)) {
                return invalid("Curve continuity requires open NURBS or their endpoints");
            }
            continue;
        }
        if (!detail::validGeometryRef(target.value().geometry, ref)) {
            return invalid("Invalid sub-element or control point index");
        }
        points[i] = pointLike(target.value().geometry, ref);
        lines[i] = kind == EntityKind::Line && ref.sub == SubElement::Whole;
        kinds[i] = points[i] ? EntityKind::Point : kind;
        circles[i] = (kind == EntityKind::Circle || kind == EntityKind::Arc) && ref.sub == SubElement::Whole;
        if (type == ConstraintType::Tangent) {
            geometries[i] = target.value().geometry;
        }
    }
    bool valid = false;
    switch (type) {
        case ConstraintType::CurveG2:
            valid = !definition.fixedPosition;
            break;
        case ConstraintType::Coincident:
            valid = (points[0] && points[1]) ||
                    (points[0] && lines[1]) ||
                    (points[1] && lines[0]) ||
                    (points[0] && circles[1]) ||
                    (points[1] && circles[0]) ||
                    (points[0] && kinds[1] == EntityKind::Nurbs) || (points[1] && kinds[0] == EntityKind::Nurbs) ||
                    (lines[0] && circles[1]) || (lines[1] && circles[0]);
            break;
        case ConstraintType::Distance:
            valid = (points[0] && circles[1]) || (points[1] && circles[0]) ||
                    (*definition.value >= 0 && ((points[0] && (points[1] || lines[1])) || (lines[0] && points[1]) ||
                                                (lines[0] && circles[1]) || (lines[1] && circles[0])));
            break;
        case ConstraintType::HorizontalDistance:
        case ConstraintType::VerticalDistance:
            valid = points[0] && points[1];
            break;
        case ConstraintType::Horizontal:
        case ConstraintType::Vertical:
            valid = count == 1 ? lines[0] : points[0] && points[1];
            break;
        case ConstraintType::Length:
            valid = lines[0];
            break;
        case ConstraintType::Perpendicular:
            valid = (lines[0] && (lines[1] || circles[1])) || (lines[1] && circles[0]);
            break;
        case ConstraintType::Angle:
            valid = count == 1 ? kinds[0] == EntityKind::Arc && *definition.value > 0 && *definition.value < 2 * std::numbers::pi
                               : lines[0] && lines[1] && *definition.value <= std::numbers::pi;
            break;
        case ConstraintType::Parallel:
        case ConstraintType::Collinear:
            valid = lines[0] && lines[1];
            break;
        case ConstraintType::Tangent:
            valid = (lines  [0] && circles[1]) ||
                    (circles[0] && lines  [1]) ||
                    (circles[0] && circles[1]);
            break;
        case ConstraintType::Equal:
            valid = (lines  [0] && lines  [1]) ||
                    (circles[0] && circles[1]);
            break;
        case ConstraintType::Radius:
        case ConstraintType::Diameter:
            valid = circles[0];
            break;
        case ConstraintType::Concentric:
            valid = circles[0] && circles[1];
            break;
        case ConstraintType::Midpoint:
            valid = ((lines[0] || kinds[0] == EntityKind::Arc) && (points[1] || lines[1] || kinds[1] == EntityKind::Arc)) ||
                    (points[0] && (lines[1] || kinds[1] == EntityKind::Arc));
            break;
        case ConstraintType::Fix:
            valid = points[0] || lines[0] || circles[0] || kinds[0] == EntityKind::Nurbs;
            break;
        case ConstraintType::Symmetric:
            valid = symmetryAxis(kinds).has_value();
            break;
    }
    if (!valid) {
        return invalid("Constraint references are incompatible with its type");
    }
    return type == ConstraintType::Tangent ? validateTangency(geometries[0], geometries[1], definition.tangencyBranch) : Status::success();
}

Result<ConstraintSolveResult> Sketch::addConstraint(const ConstraintDefinition& definition, const SolveOptions& options) {
    using Added = Result<ConstraintSolveResult>;
    const auto valid = validateConstraint(definition);
    if (!valid) {
        return Added::failure(valid.error().code, valid.error().message);
    }
    const auto targetsValid = validateSolveOptions(options);
    if (!targetsValid) {
        return Added::failure(targetsValid.error().code, targetsValid.error().message);
    }
    if (constraintIds_.getLast().get() == std::numeric_limits<int64_t>::max()) {
        return Added::failure(ErrorCode::BackendFailure, "Constraint ID space exhausted");
    }

    auto beforeSnapshot = this->snapshot();
    if (!beforeSnapshot) {
        return Added::failure(beforeSnapshot.error().code, beforeSnapshot.error().message);
    }

    const ConstraintId id(constraintIds_.generate().get());
    const auto inserted = impl_->addConstraint({id, definition});
    if (!inserted) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Added::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Added::failure(inserted.error().code, inserted.error().message);
    }

    const auto solved = impl_->solve(options);
    if (!solved) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Added::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Added::failure(solved.error().code, solved.error().message);
    }

    if (solved.value().solveStatus != SolveStatus::Converged) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Added::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Added::success({std::nullopt, solved.value()});
    }

    return Added::success({id, solved.value()});
}

Result<ConstraintBatchSolveResult> Sketch::addConstraints(std::span<const ConstraintDefinition> definitions,
                                            const SolveOptions& options) {
    ConstraintBatchSolveResult batchResult{};

    if (definitions.empty()) {
        return Result<ConstraintBatchSolveResult>::success(batchResult);
    }

    const auto targetsValid = validateSolveOptions(options);
    if (!targetsValid) {
        return Result<ConstraintBatchSolveResult>::failure(targetsValid.error().code, targetsValid.error().message);
    }

    auto beforeSnapshot = this->snapshot();
    if (!beforeSnapshot) {
        return Result<ConstraintBatchSolveResult>::failure(beforeSnapshot.error().code, beforeSnapshot.error().message);
    }

    for (auto& definition : definitions) {
        auto valid = validateConstraint(definition);
        if (!valid) {
            const auto restored = installState(beforeSnapshot.value());
            if (!restored) {
                return Result<ConstraintBatchSolveResult>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
            }
            return Result<ConstraintBatchSolveResult>::failure(valid.error().code, valid.error().message);
        }
        if (constraintIds_.getLast().get() == std::numeric_limits<int64_t>::max()) {
            const auto restored = installState(beforeSnapshot.value());
            if (!restored) {
                return Result<ConstraintBatchSolveResult>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
            }
            return Result<ConstraintBatchSolveResult>::failure(ErrorCode::BackendFailure, "Constraint ID space exhausted");
        }

        const ConstraintId id(constraintIds_.generate().get());

        const auto inserted = impl_->addConstraint({id, definition});
        if (!inserted) {
            const auto restored = installState(beforeSnapshot.value());
            if (!restored) {
                return Result<ConstraintBatchSolveResult>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
            }
            return Result<ConstraintBatchSolveResult>::failure(inserted.error().code, inserted.error().message);
        }

        batchResult.constraints.push_back(id);
    }

    const auto solved = impl_->solve(options);
    if (!solved) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Result<ConstraintBatchSolveResult>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Result<ConstraintBatchSolveResult>::failure(solved.error().code, solved.error().message);
    }

    if (solved.value().solveStatus != SolveStatus::Converged) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Result<ConstraintBatchSolveResult>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Result<ConstraintBatchSolveResult>::success({{}, solved.value()});
    }

    batchResult.diagnostics = solved.value();
    return Result<ConstraintBatchSolveResult>::success(batchResult);
}

Result<SolveDiagnostics> Sketch::updateConstraint(ConstraintId id,
                                const ConstraintDefinition& definition,
                                const SolveOptions& options) {
    auto current = constraint(id);
    if (!current) {
        return Result<SolveDiagnostics>::failure(current.error().code, current.error().message);
    }
    auto resolved = definition;
    const auto& previous = current.value().definition;
    if (resolved.type == ConstraintType::Tangent &&
        previous.type == ConstraintType::Tangent &&
        resolved.refs == previous.refs &&
        !resolved.tangencyBranch) {
        resolved.tangencyBranch = previous.tangencyBranch;
    }

    auto valid = validateConstraint(resolved);
    if (!valid) {
        return Result<SolveDiagnostics>::failure(valid.error().code, valid.error().message);
    }

    const auto targetsValid = validateSolveOptions(options);
    if (!targetsValid) {
        return Result<SolveDiagnostics>::failure(targetsValid.error().code, targetsValid.error().message);
    }

    auto beforeSnapshot = this->snapshot();
    if (!beforeSnapshot) {
        return Result<SolveDiagnostics>::failure(beforeSnapshot.error().code, beforeSnapshot.error().message);
    }

    auto status = impl_->updateConstraint({id, resolved});
    if (!status) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Result<SolveDiagnostics>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Result<SolveDiagnostics>::failure(status.error().code, status.error().message);
    }

    const auto solved = impl_->solve(options);
    if (!solved) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Result<SolveDiagnostics>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Result<SolveDiagnostics>::failure(solved.error().code, solved.error().message);
    }

    if (solved.value().solveStatus != SolveStatus::Converged) {
        const auto restored = installState(beforeSnapshot.value());
        if (!restored) {
            return Result<SolveDiagnostics>::failure(restored.error().code, "Constraint rollback failed: " + restored.error().message);
        }
        return Result<SolveDiagnostics>::success(solved.value());
    }

    return solved;
}

Status Sketch::removeConstraint(ConstraintId id) {
    auto current = constraint(id);
    if (!current) {
        return Status::failure(current.error().code, current.error().message);
    }
    return impl_->removeConstraint(id);
}

Result<SketchEntity> Sketch::entity(EntityId id) const {
    if (id.get() <= 0) {
        return Result<SketchEntity>::failure(ErrorCode::InvalidArgument, "Entity ID must be positive");
    }
    return impl_->entity(id);
}

Result<SketchConstraint> Sketch::constraint(ConstraintId id) const {
    if (id.get() <= 0) {
        return Result<SketchConstraint>::failure(ErrorCode::InvalidArgument, "Constraint ID must be positive");
    }
    return impl_->constraint(id);
}

Result<std::vector<SketchEntity>> Sketch::entities() const {
    return impl_->entities();
}

Result<std::vector<SketchEntity>> Sketch::entities(EntityKind kind) const {
    if (!validKind(kind)) {
        return Result<std::vector<SketchEntity>>::failure(ErrorCode::InvalidArgument, "Unknown entity kind");
    }
    return impl_->entities(kind);
}

Result<Vec2> Sketch::pointPosition(GeometryRef ref) const {
    auto current = entity(ref.entity);
    if (!current) {
        return Result<Vec2>::failure(current.error().code, current.error().message);
    }
    if (!pointLike(current.value().geometry, ref)) {
        return Result<Vec2>::failure(ErrorCode::InvalidArgument, "A point-like reference is required");
    }
    return Result<Vec2>::success(detail::geometryPointPosition(current.value().geometry, ref));
}

Result<std::vector<PointElement>> Sketch::pointElements() const {
    return pointElements(PointElementScope::All);
}

Result<std::vector<PointElement>> Sketch::pointElements(PointElementScope scope) const {
    switch (scope) {
        case PointElementScope::StandalonePoints:
        case PointElementScope::CurveSubElements:
        case PointElementScope::All:
            return impl_->pointElements(scope);
        default:
            return Result<std::vector<PointElement>>::failure(ErrorCode::InvalidArgument, "Unknown point-element scope");
    }
}

Result<std::vector<PointElement>> Sketch::pointElements(EntityId id) const {
    auto current = entity(id);
    if (!current) {
        return Result<std::vector<PointElement>>::failure(current.error().code, current.error().message);
    }
    std::vector<PointElement> result;
    detail::appendPointElements(result, current.value());
    return Result<std::vector<PointElement>>::success(std::move(result));
}

Result<std::vector<SketchConstraint>> Sketch::constraints() const {
    return impl_->constraints();
}

size_t Sketch::entityCount() const {
    return impl_->entityCount();
}

Result<size_t> Sketch::entityCount(EntityKind kind) const {
    if (!validKind(kind)) {
        return Result<size_t>::failure(ErrorCode::InvalidArgument, "Unknown entity kind");
    }
    return Result<size_t>::success(impl_->entityCount(kind));
}

size_t Sketch::constraintCount() const {
    return impl_->constraintCount();
}

Status Sketch::validateSolveOptions(const SolveOptions& options) const {
    if (options.targetPolicy != TargetPolicy::Require && options.targetPolicy != TargetPolicy::Prefer) {
        return invalid("Unknown target policy");
    }
    std::map<GeometryRef, Vec2> targets;
    for (const auto& target : options.pointTargets) {
        if (!finite(target.position)) {
            return invalid("Solve target must be finite");
        }
        const auto position = pointPosition(target.point);
        if (!position) {
            return Status::failure(position.error().code, position.error().message);
        }
        const auto [it, inserted] = targets.emplace(target.point, target.position);
        if (!inserted && it->second != target.position) {
            return invalid("Conflicting targets for the same point");
        }
    }
    return Status::success();
}

Result<SolveDiagnostics> Sketch::solve(const SolveOptions& options) {
    const auto valid = validateSolveOptions(options);
    if (!valid) {
        return Result<SolveDiagnostics>::failure(valid.error().code, valid.error().message);
    }
    return impl_->solve(options);
}

Result<SolveDiagnostics> Sketch::drag(const DragRequest& request, DragOptions options) {
    return dragPoints(std::span<const DragRequest>(&request, 1), options);
}

Result<SolveDiagnostics> Sketch::dragPoints(std::span<const DragRequest> requests, DragOptions options) {
    if ((options.tangency != TangencyDragPolicy::Preserve && options.tangency != TangencyDragPolicy::SwitchLineSide) ||
        !std::isfinite(options.sideSwitchTolerance) || options.sideSwitchTolerance < 0) {
        return Result<SolveDiagnostics>::failure(ErrorCode::InvalidArgument, "Invalid tangency drag options");
    }
    if (requests.empty()) {
        return Result<SolveDiagnostics>::success(SolveDiagnostics{});
    }
    std::set<GeometryRef> points;
    for (const auto& request : requests) {
        if (!finite(request.target)) {
            return Result<SolveDiagnostics>::failure(ErrorCode::InvalidArgument, "Drag target must be finite");
        }
        auto target = entity(request.point.entity);
        if (!target) {
            return Result<SolveDiagnostics>::failure(target.error().code, target.error().message);
        }
        if (!pointLike(target.value().geometry, request.point)) {
            return Result<SolveDiagnostics>::failure(ErrorCode::InvalidArgument, "Drag requires a point-like reference");
        }
        if (!points.insert(request.point).second) {
            return Result<SolveDiagnostics>::failure(ErrorCode::InvalidArgument, "Duplicate drag point");
        }
    }
    return impl_->dragPoints(requests, options);
}

Result<SolveDiagnostics> Sketch::diagnose() const {
    return impl_->diagnose();
}

Result<SketchSnapshot> Sketch::snapshot() const {
    auto geometry = impl_->entities();
    if (!geometry) {
        return Result<SketchSnapshot>::failure(geometry.error().code, geometry.error().message);
    }
    auto definitions = impl_->constraints();
    if (!definitions) {
        return Result<SketchSnapshot>::failure(definitions.error().code, definitions.error().message);
    }
    return Result<SketchSnapshot>::success(
        {std::move(geometry.value()), std::move(definitions.value()), entityIds_.getLast().get(), constraintIds_.getLast().get()});
}

Status Sketch::installState(const SketchSnapshot& state) {
    if (state.lastEntityId < 0 || state.lastConstraintId < 0) {
        return invalid("Negative snapshot ID watermark");
    }
    std::set<EntityId> entityIds;
    std::set<ConstraintId> constraintIds;
    for (const auto& e : state.entities) {
        if (e.id.get() <= 0 || e.id.get() > state.lastEntityId || !entityIds.insert(e.id).second) {
            return invalid("Invalid/duplicate snapshot entity ID");
        }
        auto valid = validateGeometry(e.geometry, true);
        if (!valid) {
            return valid;
        }
    }
    for (const auto& c : state.constraints) {
        if (c.id.get() <= 0 || c.id.get() > state.lastConstraintId || !constraintIds.insert(c.id).second) {
            return invalid("Invalid/duplicate snapshot constraint ID");
        }
    }
    auto candidate = Sketch();
    auto& staging = candidate;
    for (const auto& e : state.entities) {
        auto added = staging.impl_->addEntity(e);
        if (!added) {
            return added;
        }
    }
    for (const auto& c : state.constraints) {
        auto valid = staging.validateConstraint(c.definition);
        if (!valid) {
            return valid;
        }
        auto added = staging.impl_->addConstraint(c);
        if (!added) {
            return added;
        }
    }
    impl_.swap(staging.impl_);
    entityIds_.reset(std::max(entityIds_.getLast().get(), state.lastEntityId));
    constraintIds_.reset(std::max(constraintIds_.getLast().get(), state.lastConstraintId));
    return Status::success();
}

Status Sketch::replaceState(const SketchSnapshot& state) { return installState(state); }

void Sketch::undo() {
    if (undo_.empty()) {
        return;
    }

    redo_.push_back(std::move(undo_.back()));
    undo_.pop_back();

    if (undo_.empty()) {
        auto sketch = Sketch();
        impl_.swap(sketch.impl_);
        return;
    }

    SketchSnapshot& s = undo_.back();
    replaceState(s);
}

void Sketch::redo() {
    if (redo_.empty()) {
        return;
    }

    SketchSnapshot& s = redo_.back();
    replaceState(s);

    undo_.push_back(std::move(redo_.back()));
    redo_.pop_back();
}

void Sketch::pushState() {
    redo_.clear();

    if (undo_.size() >= maxSteps_) {
        undo_.pop_front();
    }

    undo_.push_back(snapshot().value());
}

}  // namespace core::sketch
