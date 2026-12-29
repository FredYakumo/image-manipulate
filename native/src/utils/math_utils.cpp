#include "utils/math_utils.h"

#include <cmath>
#include <numbers>

namespace imgarr::utils {

    double deg_to_rad(double degrees) {
        return degrees * (std::numbers::pi / 180.0);
    }

    double normalize_angle_deg(double degrees) {
        double normalized = std::fmod(degrees + 180.0, 360.0);
        if (normalized < 0.0) {
            normalized += 360.0;
        }
        return normalized - 180.0;
    }

    Rect2D rotated_aabb(double x, double y, double width, double height, double rotation_deg) {
        const double rad = deg_to_rad(rotation_deg);
        const double cos_v = std::abs(std::cos(rad));
        const double sin_v = std::abs(std::sin(rad));

        const double bound_w = width * cos_v + height * sin_v;
        const double bound_h = width * sin_v + height * cos_v;

        const double cx = x + width * 0.5;
        const double cy = y + height * 0.5;

        return Rect2D{
            .x = cx - bound_w * 0.5,
            .y = cy - bound_h * 0.5,
            .width = bound_w,
            .height = bound_h,
        };
    }

    double snap_value_to_grid(double value, double grid_size, double threshold, bool &out_snapped) {
        if (grid_size <= 0.0) {
            out_snapped = false;
            return value;
        }
        const double nearest = std::round(value / grid_size) * grid_size;
        if (std::abs(value - nearest) <= threshold) {
            out_snapped = true;
            return nearest;
        }
        out_snapped = false;
        return value;
    }

} // namespace imgarr::utils
