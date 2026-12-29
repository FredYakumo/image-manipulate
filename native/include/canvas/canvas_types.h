#pragma once

#include "image/image_types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace imgarr::canvas {

    struct CanvasItemInfo {
        std::string id;
        std::string name;
        std::string file_path;
        std::string format;
        int natural_width = 0;
        int natural_height = 0;
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        double rotation_deg = 0.0;
        double opacity = 1.0;
        int z_index = 0;
        bool has_exif = false;
        bool exif_stripped = false;
        bool visible = true;
        std::string preview_data_url;
    };

    struct WorkspaceBounds {
        double min_x = 0.0;
        double min_y = 0.0;
        double max_x = 0.0;
        double max_y = 0.0;
        int estimated_width = 0;
        int estimated_height = 0;
        bool has_content = false;
    };

    struct SnapSettings {
        bool snap_to_grid = true;
        bool snap_to_images = true;
        double grid_size = 32.0;
        double threshold = 8.0;
    };

    struct GuideLine {
        /// "vertical" or "horizontal"
        std::string orientation;
        double position = 0.0;
        double start = 0.0;
        double end = 0.0;
        /// "grid" or "image"
        std::string source;
    };

    struct SnapResult {
        double x = 0.0;
        double y = 0.0;
        double width = 0.0;
        double height = 0.0;
        bool snapped_x = false;
        bool snapped_y = false;
        std::vector<GuideLine> guides;
    };

    struct ItemTransformUpdate {
        std::optional<double> x_opt;
        std::optional<double> y_opt;
        std::optional<double> width_opt;
        std::optional<double> height_opt;
        std::optional<double> rotation_deg_opt;
        std::optional<double> opacity_opt;
        std::optional<bool> visible_opt;
    };

    struct ExportOptions {
        std::string output_path;
        std::string format = "png";
        int quality = 92;
        double scale = 1.0;
        image::ColorRgba background{0, 0, 0, 0};
        bool transparent_background = true;
        bool strip_exif = true;
    };

    struct ExportResult {
        std::string output_path;
        int width = 0;
        int height = 0;
        std::size_t bytes_written = 0;
        std::string format;
    };

    struct CanvasSnapshot {
        std::vector<CanvasItemInfo> items;
        WorkspaceBounds bounds;
        SnapSettings snap_settings;
        bool dirty = false;
    };

} // namespace imgarr::canvas
