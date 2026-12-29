#pragma once

#include <algorithm>
#include <cmath>

namespace imgarr::utils {

    struct Rect2D {
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
    };

    struct Point2D {
        double x = 0.0;
        double y = 0.0;
    };

    /// Convert degrees to radians.
    double deg_to_rad(double degrees);

    /// Normalize an angle in degrees to the range [-180, 180).
    double normalize_angle_deg(double degrees);

    /// Compute the axis-aligned bounding box of a rectangle rotated around its center.
    Rect2D rotated_aabb(double x, double y, double width, double height, double rotation_deg);

    /// Snap a coordinate value to the nearest grid line if within threshold.
    /// Returns the snapped value and sets out_snapped when snapping occurs.
    double snap_value_to_grid(double value, double grid_size, double threshold, bool &out_snapped);

    /// Clamp a double value into [min_val, max_val].
    inline double clamp_double(double value, double min_val, double max_val) {
        return std::clamp(value, min_val, max_val);
    }

    /// Round a double to the nearest integer pixel coordinate, clamped to at least 1.
    inline int to_pixel_size(double value) {
        return std::max(1, static_cast<int>(std::lround(value)));
    }

} // namespace imgarr::utils
