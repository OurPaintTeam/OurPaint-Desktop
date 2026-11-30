#include "SketchGeometryProvider.h"

#include "SnapObjectUtils.h"

namespace snap::util
{
    std::optional<SketchEntity> findEntity(const core::sketch::Sketch& sketch, core::sketch::EntityId id)
    {
        auto found = sketch.entity(id);
        if (!found)
        {
            return std::nullopt;
        }
        return found.value();
    }

    std::optional<core::sketch::SketchGeometry> geometryOf(const core::sketch::Sketch& sketch, GeometryRef ref)
    {
        if (ref.sub != core::sketch::SubElement::Whole)
        {
            auto point = sketch.pointPosition(ref);
            if (!point)
            {
                return std::nullopt;
            }
            return core::sketch::SketchGeometry{Point2{point.value()}};
        }

        auto entity = findEntity(sketch, ref.entity);
        if (!entity)
        {
            return std::nullopt;
        }
        return entity->geometry;
    }

    std::vector<core::sketch::PointElement> pointElements(
        const core::sketch::Sketch& sketch,
        const std::vector<GeometryRef>& forbidden)
    {
        std::vector<core::sketch::PointElement> result;
        auto elements = sketch.pointElements(core::sketch::PointElementScope::All);
        if (!elements)
        {
            return result;
        }

        result.reserve(elements.value().size());
        for (const auto& element : elements.value())
        {
            if (!isForbidden(element.ref, forbidden))
            {
                result.push_back(element);
            }
        }
        return result;
    }
} // namespace snap::util
