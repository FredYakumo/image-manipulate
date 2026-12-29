#pragma once

#include "canvas/canvas_types.h"
#include "image/image_types.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace imgarr::canvas {

    /// Authoritative state manager and image compositor for the arrangement canvas.
    /// Thread-safe via internal mutex; heavy I/O and rendering run on copied snapshots when invoked asynchronously.
    class CanvasEngine {
      public:
        CanvasEngine() = default;
        ~CanvasEngine() = default;

        CanvasEngine(const CanvasEngine &) = delete;
        CanvasEngine &operator=(const CanvasEngine &) = delete;

        /// Decode an image file and add it to the canvas. Returns the created item descriptor.
        image::Result<CanvasItemInfo> add_image_file(const std::string &path);

        /// Remove an item by ID from the canvas.
        image::Result<bool> remove_item(const std::string &item_id);

        /// Clear all items from the canvas.
        void clear_items();

        /// Update transform / visibility / opacity for an item.
        image::Result<CanvasItemInfo> update_item_transform(const std::string &item_id,
                                                            const ItemTransformUpdate &update);

        /// Reset an item to its original natural dimensions while keeping its center fixed.
        image::Result<CanvasItemInfo> reset_item_to_original_size(const std::string &item_id);

        /// Move an item up or down in z-order ("front", "back", "forward", "backward").
        image::Result<CanvasSnapshot> reorder_item(const std::string &item_id, const std::string &direction);

        /// Update snapping configuration.
        SnapSettings update_snap_settings(const SnapSettings &settings);

        /// Compute snapped position/size and alignment guides for an item interaction.
        SnapResult compute_snap(const std::string &item_id, double x, double y, double width, double height,
                                const std::string &mode);

        /// Retrieve EXIF metadata entries for a canvas item.
        image::Result<image::ExifData> get_item_exif(const std::string &item_id);

        /// Strip EXIF metadata for a canvas item (and optionally rewrite the source file when persist_to_disk is true).
        image::Result<CanvasItemInfo> strip_item_exif(const std::string &item_id, bool persist_to_disk);

        /// Export the composed canvas preserving the exact original aspect ratio of the workspace bounding box.
        image::Result<ExportResult> export_canvas(const ExportOptions &options);

        /// Save the canvas (or single active item) directly to its source file path or to a specified path.
        image::Result<ExportResult> save_canvas(const std::string &target_path_override, int quality,
                                                bool transparent_background, const image::ColorRgba &background);

        /// Return the complete current canvas snapshot (without duplicating large preview URLs if omitted).
        CanvasSnapshot get_snapshot(bool include_previews = true) const;

        /// Compute current estimated workspace bounds.
        WorkspaceBounds get_workspace_bounds() const;

      private:
        struct InternalItem {
            CanvasItemInfo info;
            image::RgbaImage image;
            std::vector<std::uint8_t> raw_bytes;
            image::ExifData exif;
        };

        WorkspaceBounds compute_bounds_locked() const;
        void normalize_z_order_locked();
        CanvasSnapshot build_snapshot_locked(bool include_previews) const;
        image::Result<image::RgbaImage> render_composed_image(const ExportOptions &options,
                                                              WorkspaceBounds &out_bounds) const;

        mutable std::mutex mutex_;
        std::vector<std::shared_ptr<InternalItem>> item_list_;
        SnapSettings snap_settings_;
        bool dirty_ = false;
        std::uint64_t next_id_ = 1;
    };

} // namespace imgarr::canvas
