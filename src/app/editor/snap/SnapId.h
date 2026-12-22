#ifndef OURPAINT_SNAPID_H
#define OURPAINT_SNAPID_H

namespace snap
{
    enum class SnapId
    {
        Coincident,
        Rays,
        Concentric,
        Collinear,
        Midpoint,
        Quadrants,
        Parallel,
        Perpendicular,
        Tangent,
        Horizontal,
        Vertical
    };
} // namespace snap

#endif // OURPAINT_SNAPID_H
