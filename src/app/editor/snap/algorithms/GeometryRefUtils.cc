#include "GeometryRefUtils.h"

#include <algorithm>

namespace snap::util
{
    Vec2 toVec(Point2 point) noexcept
    {
        return point.position;
    }

    Point2 toPoint(Vec2 point) noexcept
    {
        return Point2{point};
    }

    Line2 toLine(Vec2 start, Vec2 end) noexcept
    {
        return Line2{start, end};
    }

    std::vector<GeometryRef> uniqueRefs(const std::vector<GeometryRef>& refs)
    {
        std::vector<GeometryRef> result;
        result.reserve(refs.size());
        for (const auto& ref : refs)
        {
            if (std::find(result.begin(), result.end(), ref) == result.end())
            {
                result.push_back(ref);
            }
        }
        return result;
    }
} // namespace snap::util
