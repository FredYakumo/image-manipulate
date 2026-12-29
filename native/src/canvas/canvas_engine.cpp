#include "canvas/canvas_engine.h"

#include "image/exif_service.h"
#include "image/image_codec.h"
#include "utils/byte_utils.h"
#include "utils/math_utils.h"
#include "utils/path_utils.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace imgarr::canvas {

    namespace {

        constexpr int MAX_PREVIEW_DIM = 1400;
        constexpr int MAX_EXPORT_DIM = 16384;
        constexpr double MIN_ITEM_SIZE = 16.0;

        struct CandidateSnap {
            bool valid = false;
            double delta = 0.0;
            double abs_delta = std::numeric_limits<double>::infinity();
            double guide_pos = 0.0;
            double guide_start = 0.0;
            double guide_end = 0.0;
            std::string source;
        };

        void consider_snap(CandidateSnap &best, double delta, double threshold, double guide_pos, double guide_start,
                           double guide_end, const char *source) {
            const double abs_d = std::abs(delta);
            if (abs_d <= threshold && abs_d < best.abs_delta) {
                best.valid = true;
                best.delta = delta;
                best.abs_delta = abs_d;
                best.guide_pos = guide_pos;
                best.guide_start = guide_start;
                best.guide_end = guide_end;
                best.source = source;
            }
        }

        std::string make_preview_data_url(const image::RgbaImage &source) {
            const image::RgbaImage preview = image::create_preview_image(source, MAX_PREVIEW_DIM);
            image::EncodeOptions opts;
            opts.format = image::ImageFormat::Png;
            auto encoded = image::encode_image_bytes(preview, opts);
            if (!encoded.ok || !encoded.value_opt.has_value()) {
                return {};
            }
            return "data:image/png;base64," + utils::base64_encode(*encoded.value_opt);
        }

        /// Bilinear sample an RGBA8888 image at fractional coordinates (sx, sy) in [0, w-1] x [0, h-1].
        /// Returns premultiplied RGBA floats in [0, 255].
        void sample_bilinear_premul(const image::RgbaImage &src, double sx, double sy, double out_premul[4]) {
            const int max_x = src.width - 1;
            const int max_y = src.height - 1;
            if (sx < -0.5 || sy < -0.5 || sx > static_cast<double>(max_x) + 0.5 ||
                sy > static_cast<double>(max_y) + 0.5) {
                out_premul[0] = out_premul[1] = out_premul[2] = out_premul[3] = 0.0;
                return;
            }

            const double cx = std::clamp(sx, 0.0, static_cast<double>(max_x));
            const double cy = std::clamp(sy, 0.0, static_cast<double>(max_y));
            const int x0 = static_cast<int>(std::floor(cx));
            const int y0 = static_cast<int>(std::floor(cy));
            const int x1 = std::min(x0 + 1, max_x);
            const int y1 = std::min(y0 + 1, max_y);
            const double fx = cx - x0;
            const double fy = cy - y0;

            auto load = [&](int px, int py, double dst[4]) {
                const std::uint8_t *p = src.pixels.data() + (static_cast<std::size_t>(py) * src.width + px) * 4;
                const double a = static_cast<double>(p[3]) / 255.0;
                dst[0] = static_cast<double>(p[0]) * a;
                dst[1] = static_cast<double>(p[1]) * a;
                dst[2] = static_cast<double>(p[2]) * a;
                dst[3] = static_cast<double>(p[3]);
            };

            double p00[4], p10[4], p01[4], p11[4];
            load(x0, y0, p00);
            load(x1, y0, p10);
            load(x0, y1, p01);
            load(x1, y1, p11);

            for (int c = 0; c < 4; ++c) {
                const double top = p00[c] * (1.0 - fx) + p10[c] * fx;
                const double bot = p01[c] * (1.0 - fx) + p11[c] * fx;
                out_premul[c] = top * (1.0 - fy) + bot * fy;
            }
        }

        void blend_item_onto_canvas(image::RgbaImage &dst, double origin_x, double origin_y, double scale,
                                    const CanvasItemInfo &info, const image::RgbaImage &src) {
            if (!src.valid() || !info.visible || info.opacity <= 0.0 || info.width <= 0.0 || info.height <= 0.0) {
                return;
            }

            const utils::Rect2D aabb = utils::rotated_aabb(info.x, info.y, info.width, info.height, info.rotation_deg);
            const int min_dx = std::max(0, static_cast<int>(std::floor((aabb.x - origin_x) * scale)) - 1);
            const int min_dy = std::max(0, static_cast<int>(std::floor((aabb.y - origin_y) * scale)) - 1);
            const int max_dx =
                std::min(dst.width - 1, static_cast<int>(std::ceil((aabb.x + aabb.width - origin_x) * scale)) + 1);
            const int max_dy =
                std::min(dst.height - 1, static_cast<int>(std::ceil((aabb.y + aabb.height - origin_y) * scale)) + 1);

            if (min_dx > max_dx || min_dy > max_dy) {
                return;
            }

            const double rad = utils::deg_to_rad(-info.rotation_deg);
            const double cos_r = std::cos(rad);
            const double sin_r = std::sin(rad);

            const double item_cx = info.x + info.width * 0.5;
            const double item_cy = info.y + info.height * 0.5;
            const double inv_scale = 1.0 / scale;
            const double src_sx_factor = static_cast<double>(src.width) / info.width;
            const double src_sy_factor = static_cast<double>(src.height) / info.height;
            const double item_opacity = std::clamp(info.opacity, 0.0, 1.0);

            for (int dy = min_dy; dy <= max_dy; ++dy) {
                const double world_y = origin_y + (static_cast<double>(dy) + 0.5) * inv_scale;
                const double rel_y = world_y - item_cy;
                std::uint8_t *row = dst.pixels.data() + static_cast<std::size_t>(dy) * dst.width * 4;

                for (int dx = min_dx; dx <= max_dx; ++dx) {
                    const double world_x = origin_x + (static_cast<double>(dx) + 0.5) * inv_scale;
                    const double rel_x = world_x - item_cx;

                    // Rotate into item's local space
                    const double local_x = rel_x * cos_r - rel_y * sin_r;
                    const double local_y = rel_x * sin_r + rel_y * cos_r;

                    const double u = local_x + info.width * 0.5;
                    const double v = local_y + info.height * 0.5;
                    if (u < 0.0 || v < 0.0 || u > info.width || v > info.height) {
                        continue;
                    }

                    const double sx = u * src_sx_factor - 0.5;
                    const double sy = v * src_sy_factor - 0.5;

                    double sp[4]{};
                    sample_bilinear_premul(src, sx, sy, sp);
                    sp[0] *= item_opacity;
                    sp[1] *= item_opacity;
                    sp[2] *= item_opacity;
                    sp[3] *= item_opacity;

                    if (sp[3] <= 0.001) {
                        continue;
                    }

                    std::uint8_t *out = row + dx * 4;
                    const double src_a = sp[3] / 255.0;
                    const double dst_a = static_cast<double>(out[3]) / 255.0;
                    const double out_a = src_a + dst_a * (1.0 - src_a);

                    if (out_a <= 0.0001) {
                        out[0] = out[1] = out[2] = out[3] = 0;
                        continue;
                    }

                    const double dst_r_p = static_cast<double>(out[0]) * dst_a;
                    const double dst_g_p = static_cast<double>(out[1]) * dst_a;
                    const double dst_b_p = static_cast<double>(out[2]) * dst_a;

                    const double out_r = (sp[0] + dst_r_p * (1.0 - src_a)) / out_a;
                    const double out_g = (sp[1] + dst_g_p * (1.0 - src_a)) / out_a;
                    const double out_b = (sp[2] + dst_b_p * (1.0 - src_a)) / out_a;

                    out[0] = static_cast<std::uint8_t>(std::clamp(std::lround(out_r), 0L, 255L));
                    out[1] = static_cast<std::uint8_t>(std::clamp(std::lround(out_g), 0L, 255L));
                    out[2] = static_cast<std::uint8_t>(std::clamp(std::lround(out_b), 0L, 255L));
                    out[3] = static_cast<std::uint8_t>(std::clamp(std::lround(out_a * 255.0), 0L, 255L));
                }
            }
        }

    } // namespace

    image::Result<CanvasItemInfo> CanvasEngine::add_image_file(const std::string &path) {
        std::vector<std::uint8_t> raw_bytes;
        std::string read_err;
        if (!utils::read_file_bytes(path, raw_bytes, read_err)) {
            return image::Result<CanvasItemInfo>::failure("FILE_READ_FAILED", read_err);
        }

        auto decoded = image::decode_image_file(path);
        if (!decoded.ok || !decoded.value_opt.has_value()) {
            return image::Result<CanvasItemInfo>::failure(decoded.error_code, decoded.error_message);
        }

        image::ExifData exif = image::read_exif_from_bytes(raw_bytes);
        image::RgbaImage img = std::move(*decoded.value_opt);
        const std::string preview_url = make_preview_data_url(img);

        auto item = std::make_shared<InternalItem>();
        item->info.name = utils::get_filename(path);
        item->info.file_path = path;
        item->info.format = utils::format_to_string(img.source_format);
        item->info.natural_width = img.width;
        item->info.natural_height = img.height;
        item->info.width = static_cast<double>(img.width);
        item->info.height = static_cast<double>(img.height);
        item->info.rotation_deg = 0.0;
        item->info.opacity = 1.0;
        item->info.visible = true;
        item->info.has_exif = exif.has_exif;
        item->info.exif_stripped = false;
        item->info.preview_data_url = preview_url;
        item->image = std::move(img);
        item->raw_bytes = std::move(raw_bytes);
        item->exif = std::move(exif);

        CanvasItemInfo created_info;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            item->info.id = "img_" + std::to_string(next_id_++);
            item->info.z_index = static_cast<int>(item_list_.size());

            // Offset newly added images slightly from the previous one so they do not fully overlap
            if (!item_list_.empty()) {
                const double offset = static_cast<double>(item_list_.size() % 8) * 48.0;
                item->info.x = 64.0 + offset;
                item->info.y = 64.0 + offset;
            } else {
                item->info.x = 0.0;
                item->info.y = 0.0;
            }
            created_info = item->info;
            item_list_.push_back(std::move(item));
            dirty_ = true;
        }

        return image::Result<CanvasItemInfo>::success(std::move(created_info));
    }

    image::Result<bool> CanvasEngine::remove_item(const std::string &item_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
            return ptr->info.id == item_id;
        });
        if (it == item_list_.end()) {
            return image::Result<bool>::failure("ITEM_NOT_FOUND", "未找到指定图片");
        }
        item_list_.erase(it);
        normalize_z_order_locked();
        dirty_ = true;
        return image::Result<bool>::success(true);
    }

    void CanvasEngine::clear_items() {
        std::lock_guard<std::mutex> lock(mutex_);
        item_list_.clear();
        dirty_ = false;
    }

    image::Result<CanvasItemInfo> CanvasEngine::update_item_transform(const std::string &item_id,
                                                                      const ItemTransformUpdate &update) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
            return ptr->info.id == item_id;
        });
        if (it == item_list_.end()) {
            return image::Result<CanvasItemInfo>::failure("ITEM_NOT_FOUND", "未找到指定图片");
        }

        CanvasItemInfo &info = (*it)->info;
        if (update.x_opt.has_value()) {
            info.x = *update.x_opt;
        }
        if (update.y_opt.has_value()) {
            info.y = *update.y_opt;
        }
        if (update.width_opt.has_value()) {
            info.width = std::max(MIN_ITEM_SIZE, *update.width_opt);
        }
        if (update.height_opt.has_value()) {
            info.height = std::max(MIN_ITEM_SIZE, *update.height_opt);
        }
        if (update.rotation_deg_opt.has_value()) {
            info.rotation_deg = utils::normalize_angle_deg(*update.rotation_deg_opt);
        }
        if (update.opacity_opt.has_value()) {
            info.opacity = utils::clamp_double(*update.opacity_opt, 0.0, 1.0);
        }
        if (update.visible_opt.has_value()) {
            info.visible = *update.visible_opt;
        }
        dirty_ = true;

        CanvasItemInfo copy = info;
        copy.preview_data_url.clear();
        return image::Result<CanvasItemInfo>::success(std::move(copy));
    }

    image::Result<CanvasItemInfo> CanvasEngine::reset_item_to_original_size(const std::string &item_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
            return ptr->info.id == item_id;
        });
        if (it == item_list_.end()) {
            return image::Result<CanvasItemInfo>::failure("ITEM_NOT_FOUND", "未找到指定图片");
        }

        CanvasItemInfo &info = (*it)->info;
        const double cx = info.x + info.width * 0.5;
        const double cy = info.y + info.height * 0.5;
        info.width = static_cast<double>(info.natural_width);
        info.height = static_cast<double>(info.natural_height);
        info.x = cx - info.width * 0.5;
        info.y = cy - info.height * 0.5;
        dirty_ = true;

        CanvasItemInfo copy = info;
        copy.preview_data_url.clear();
        return image::Result<CanvasItemInfo>::success(std::move(copy));
    }

    image::Result<CanvasSnapshot> CanvasEngine::reorder_item(const std::string &item_id, const std::string &direction) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
            return ptr->info.id == item_id;
        });
        if (it == item_list_.end()) {
            return image::Result<CanvasSnapshot>::failure("ITEM_NOT_FOUND", "未找到指定图片");
        }

        const std::size_t idx = static_cast<std::size_t>(std::distance(item_list_.begin(), it));
        if (direction == "front" && idx + 1 < item_list_.size()) {
            auto item = *it;
            item_list_.erase(it);
            item_list_.push_back(std::move(item));
        } else if (direction == "back" && idx > 0) {
            auto item = *it;
            item_list_.erase(it);
            item_list_.insert(item_list_.begin(), std::move(item));
        } else if (direction == "forward" && idx + 1 < item_list_.size()) {
            std::swap(item_list_[idx], item_list_[idx + 1]);
        } else if (direction == "backward" && idx > 0) {
            std::swap(item_list_[idx], item_list_[idx - 1]);
        }

        normalize_z_order_locked();
        dirty_ = true;
        return image::Result<CanvasSnapshot>::success(build_snapshot_locked(false));
    }

    SnapSettings CanvasEngine::update_snap_settings(const SnapSettings &settings) {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_settings_.snap_to_grid = settings.snap_to_grid;
        snap_settings_.snap_to_images = settings.snap_to_images;
        snap_settings_.grid_size = std::clamp(settings.grid_size, 4.0, 256.0);
        snap_settings_.threshold = std::clamp(settings.threshold, 1.0, 48.0);
        return snap_settings_;
    }

    SnapResult CanvasEngine::compute_snap(const std::string &item_id, double x, double y, double width, double height,
                                          const std::string &mode) {
        std::lock_guard<std::mutex> lock(mutex_);
        SnapResult result;
        result.x = x;
        result.y = y;
        result.width = width;
        result.height = height;

        const double threshold = snap_settings_.threshold;
        const double grid = snap_settings_.grid_size;

        CandidateSnap best_x;
        CandidateSnap best_y;

        if (mode == "move") {
            const double left = x;
            const double right = x + width;
            const double cx = x + width * 0.5;
            const double top = y;
            const double bottom = y + height;
            const double cy = y + height * 0.5;

            if (snap_settings_.snap_to_images) {
                for (const auto &other_ptr : item_list_) {
                    if (other_ptr->info.id == item_id || !other_ptr->info.visible) {
                        continue;
                    }
                    const auto ob = utils::rotated_aabb(other_ptr->info.x, other_ptr->info.y, other_ptr->info.width,
                                                        other_ptr->info.height, other_ptr->info.rotation_deg);
                    const double o_left = ob.x;
                    const double o_right = ob.x + ob.width;
                    const double o_cx = ob.x + ob.width * 0.5;
                    const double o_top = ob.y;
                    const double o_bottom = ob.y + ob.height;
                    const double o_cy = ob.y + ob.height * 0.5;

                    const double v_start = std::min(top, o_top) - 16.0;
                    const double v_end = std::max(bottom, o_bottom) + 16.0;
                    const double h_start = std::min(left, o_left) - 16.0;
                    const double h_end = std::max(right, o_right) + 16.0;

                    const double target_xs[3] = {o_left, o_cx, o_right};
                    const double source_xs[3] = {left, cx, right};
                    for (double sx : source_xs) {
                        for (double tx : target_xs) {
                            consider_snap(best_x, tx - sx, threshold, tx, v_start, v_end, "image");
                        }
                    }

                    const double target_ys[3] = {o_top, o_cy, o_bottom};
                    const double source_ys[3] = {top, cy, bottom};
                    for (double sy : source_ys) {
                        for (double ty : target_ys) {
                            consider_snap(best_y, ty - sy, threshold, ty, h_start, h_end, "image");
                        }
                    }
                }
            }

            if (snap_settings_.snap_to_grid && grid > 0.0) {
                if (!best_x.valid) {
                    const double snap_l = std::round(left / grid) * grid;
                    consider_snap(best_x, snap_l - left, threshold, snap_l, top - 24.0, bottom + 24.0, "grid");
                }
                if (!best_y.valid) {
                    const double snap_t = std::round(top / grid) * grid;
                    consider_snap(best_y, snap_t - top, threshold, snap_t, left - 24.0, right + 24.0, "grid");
                }
            }

            if (best_x.valid) {
                result.x += best_x.delta;
                result.snapped_x = true;
                result.guides.push_back(GuideLine{
                    .orientation = "vertical",
                    .position = best_x.guide_pos,
                    .start = best_x.guide_start,
                    .end = best_x.guide_end,
                    .source = best_x.source,
                });
            }
            if (best_y.valid) {
                result.y += best_y.delta;
                result.snapped_y = true;
                result.guides.push_back(GuideLine{
                    .orientation = "horizontal",
                    .position = best_y.guide_pos,
                    .start = best_y.guide_start,
                    .end = best_y.guide_end,
                    .source = best_y.source,
                });
            }
        } else if (snap_settings_.snap_to_grid && grid > 0.0) {
            // Resize mode: snap width/height to grid increment
            bool sx = false;
            bool sy = false;
            const double snapped_right = utils::snap_value_to_grid(x + width, grid, threshold, sx);
            const double snapped_bottom = utils::snap_value_to_grid(y + height, grid, threshold, sy);
            if (sx && snapped_right - x >= MIN_ITEM_SIZE) {
                result.width = snapped_right - x;
                result.snapped_x = true;
            }
            if (sy && snapped_bottom - y >= MIN_ITEM_SIZE) {
                result.height = snapped_bottom - y;
                result.snapped_y = true;
            }
        }

        return result;
    }

    image::Result<image::ExifData> CanvasEngine::get_item_exif(const std::string &item_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
            return ptr->info.id == item_id;
        });
        if (it == item_list_.end()) {
            return image::Result<image::ExifData>::failure("ITEM_NOT_FOUND", "未找到指定图片");
        }
        return image::Result<image::ExifData>::success((*it)->exif);
    }

    image::Result<CanvasItemInfo> CanvasEngine::strip_item_exif(const std::string &item_id, bool persist_to_disk) {
        std::shared_ptr<InternalItem> item;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto it = std::find_if(item_list_.begin(), item_list_.end(), [&](const auto &ptr) {
                return ptr->info.id == item_id;
            });
            if (it == item_list_.end()) {
                return image::Result<CanvasItemInfo>::failure("ITEM_NOT_FOUND", "未找到指定图片");
            }
            item = *it;
        }

        // Attempt lossless container strip; fall back to clean re-encode without metadata
        std::vector<std::uint8_t> clean_bytes;
        auto stripped = image::strip_exif_from_bytes(item->raw_bytes);
        if (stripped.ok && stripped.value_opt.has_value()) {
            clean_bytes = std::move(*stripped.value_opt);
        } else {
            image::EncodeOptions opts;
            opts.format = item->image.source_format == image::ImageFormat::Unknown ? image::ImageFormat::Png
                                                                                    : item->image.source_format;
            opts.quality = 95;
            auto reencoded = image::encode_image_bytes(item->image, opts);
            if (!reencoded.ok || !reencoded.value_opt.has_value()) {
                return image::Result<CanvasItemInfo>::failure(reencoded.error_code, reencoded.error_message);
            }
            clean_bytes = std::move(*reencoded.value_opt);
        }

        if (persist_to_disk && !item->info.file_path.empty()) {
            std::string write_err;
            if (!utils::write_file_bytes(item->info.file_path, clean_bytes, write_err)) {
                return image::Result<CanvasItemInfo>::failure("FILE_WRITE_FAILED", write_err);
            }
        }

        CanvasItemInfo updated_info;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            item->raw_bytes = std::move(clean_bytes);
            item->exif = image::ExifData{};
            item->exif.format = item->info.format;
            item->info.has_exif = false;
            item->info.exif_stripped = true;
            updated_info = item->info;
            updated_info.preview_data_url.clear();
        }
        return image::Result<CanvasItemInfo>::success(std::move(updated_info));
    }

    image::Result<image::RgbaImage> CanvasEngine::render_composed_image(const ExportOptions &options,
                                                                        WorkspaceBounds &out_bounds) const {
        std::vector<std::shared_ptr<InternalItem>> items_copy;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            out_bounds = compute_bounds_locked();
            items_copy = item_list_;
        }

        if (!out_bounds.has_content || items_copy.empty()) {
            return image::Result<image::RgbaImage>::failure("EMPTY_CANVAS", "画布中没有可导出的图片");
        }

        const double raw_w = out_bounds.max_x - out_bounds.min_x;
        const double raw_h = out_bounds.max_y - out_bounds.min_y;
        const double aspect = raw_w / std::max(1e-6, raw_h);
        double scale = std::clamp(options.scale, 0.05, 8.0);

        int out_w = utils::to_pixel_size(raw_w * scale);
        int out_h = utils::to_pixel_size(raw_h * scale);

        // Preserve exact aspect ratio if clamping against maximum allowed texture dimension
        if (out_w > MAX_EXPORT_DIM || out_h > MAX_EXPORT_DIM) {
            if (out_w >= out_h) {
                out_w = MAX_EXPORT_DIM;
                out_h = utils::to_pixel_size(static_cast<double>(out_w) / aspect);
            } else {
                out_h = MAX_EXPORT_DIM;
                out_w = utils::to_pixel_size(static_cast<double>(out_h) * aspect);
            }
            scale = static_cast<double>(out_w) / raw_w;
        }

        image::RgbaImage canvas;
        canvas.width = out_w;
        canvas.height = out_h;
        canvas.pixels.resize(static_cast<std::size_t>(out_w) * static_cast<std::size_t>(out_h) * 4);

        const image::ColorRgba bg = options.transparent_background ? image::ColorRgba{0, 0, 0, 0} : options.background;
        for (std::size_t i = 0; i < canvas.pixels.size(); i += 4) {
            canvas.pixels[i + 0] = bg.r;
            canvas.pixels[i + 1] = bg.g;
            canvas.pixels[i + 2] = bg.b;
            canvas.pixels[i + 3] = bg.a;
        }

        for (const auto &item : items_copy) {
            blend_item_onto_canvas(canvas, out_bounds.min_x, out_bounds.min_y, scale, item->info, item->image);
        }
        return image::Result<image::RgbaImage>::success(std::move(canvas));
    }

    image::Result<ExportResult> CanvasEngine::export_canvas(const ExportOptions &options) {
        if (options.output_path.empty()) {
            return image::Result<ExportResult>::failure("INVALID_PATH", "导出路径不能为空");
        }

        WorkspaceBounds bounds;
        auto rendered = render_composed_image(options, bounds);
        if (!rendered.ok || !rendered.value_opt.has_value()) {
            return image::Result<ExportResult>::failure(rendered.error_code, rendered.error_message);
        }

        image::ImageFormat fmt = utils::parse_format_string(options.format);
        if (fmt == image::ImageFormat::Unknown) {
            fmt = utils::detect_format_from_extension(options.output_path);
        }
        if (fmt == image::ImageFormat::Unknown || fmt == image::ImageFormat::Tiff) {
            fmt = image::ImageFormat::Png;
        }

        image::EncodeOptions enc_opts;
        enc_opts.format = fmt;
        enc_opts.quality = std::clamp(options.quality, 1, 100);
        enc_opts.preserve_metadata = false;

        auto encoded = image::encode_image_bytes(*rendered.value_opt, enc_opts);
        if (!encoded.ok || !encoded.value_opt.has_value()) {
            return image::Result<ExportResult>::failure(encoded.error_code, encoded.error_message);
        }

        std::string write_err;
        if (!utils::write_file_bytes(options.output_path, *encoded.value_opt, write_err)) {
            return image::Result<ExportResult>::failure("FILE_WRITE_FAILED", write_err);
        }

        ExportResult res;
        res.output_path = options.output_path;
        res.width = rendered.value_opt->width;
        res.height = rendered.value_opt->height;
        res.bytes_written = encoded.value_opt->size();
        res.format = utils::format_to_string(fmt);
        return image::Result<ExportResult>::success(std::move(res));
    }

    image::Result<ExportResult> CanvasEngine::save_canvas(const std::string &target_path_override, int quality,
                                                          bool transparent_background,
                                                          const image::ColorRgba &background) {
        std::string target_path = target_path_override;
        if (target_path.empty()) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (item_list_.size() == 1 && !item_list_[0]->info.file_path.empty()) {
                target_path = item_list_[0]->info.file_path;
            } else if (item_list_.empty()) {
                return image::Result<ExportResult>::failure("EMPTY_CANVAS", "画布为空，没有可保存的内容");
            } else {
                return image::Result<ExportResult>::failure("NEED_SAVE_PATH", "多图编排请使用另存为选择保存路径");
            }
        }

        image::ImageFormat fmt = utils::detect_format_from_extension(target_path);
        if (fmt == image::ImageFormat::Unknown || fmt == image::ImageFormat::Tiff) {
            fmt = image::ImageFormat::Png;
        }

        ExportOptions opts;
        opts.output_path = target_path;
        opts.format = utils::format_to_string(fmt);
        opts.quality = quality;
        opts.scale = 1.0;
        opts.transparent_background = transparent_background && (fmt != image::ImageFormat::Jpeg);
        opts.background = background;
        opts.strip_exif = true;

        auto res = export_canvas(opts);
        if (res.ok) {
            std::lock_guard<std::mutex> lock(mutex_);
            dirty_ = false;
        }
        return res;
    }

    WorkspaceBounds CanvasEngine::compute_bounds_locked() const {
        WorkspaceBounds bounds;
        bool first = true;

        for (const auto &item : item_list_) {
            if (!item->info.visible) {
                continue;
            }
            const auto box = utils::rotated_aabb(item->info.x, item->info.y, item->info.width, item->info.height,
                                                 item->info.rotation_deg);
            if (first) {
                bounds.min_x = box.x;
                bounds.min_y = box.y;
                bounds.max_x = box.x + box.width;
                bounds.max_y = box.y + box.height;
                first = false;
            } else {
                bounds.min_x = std::min(bounds.min_x, box.x);
                bounds.min_y = std::min(bounds.min_y, box.y);
                bounds.max_x = std::max(bounds.max_x, box.x + box.width);
                bounds.max_y = std::max(bounds.max_y, box.y + box.height);
            }
        }

        if (!first) {
            bounds.has_content = true;
            bounds.estimated_width = utils::to_pixel_size(bounds.max_x - bounds.min_x);
            bounds.estimated_height = utils::to_pixel_size(bounds.max_y - bounds.min_y);
        }
        return bounds;
    }

    void CanvasEngine::normalize_z_order_locked() {
        for (std::size_t i = 0; i < item_list_.size(); ++i) {
            item_list_[i]->info.z_index = static_cast<int>(i);
        }
    }

    CanvasSnapshot CanvasEngine::build_snapshot_locked(bool include_previews) const {
        CanvasSnapshot snap;
        snap.bounds = compute_bounds_locked();
        snap.snap_settings = snap_settings_;
        snap.dirty = dirty_;
        snap.items.reserve(item_list_.size());
        for (const auto &item : item_list_) {
            CanvasItemInfo info = item->info;
            if (!include_previews) {
                info.preview_data_url.clear();
            }
            snap.items.push_back(std::move(info));
        }
        return snap;
    }

    CanvasSnapshot CanvasEngine::get_snapshot(bool include_previews) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return build_snapshot_locked(include_previews);
    }

    WorkspaceBounds CanvasEngine::get_workspace_bounds() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return compute_bounds_locked();
    }

} // namespace imgarr::canvas
