#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace imgarr::image {

    enum class ImageFormat {
        Unknown,
        Png,
        Jpeg,
        Webp,
        Tiff
    };

    struct RgbaImage {
        int width = 0;
        int height = 0;
        /// Row-major RGBA8888 pixels (width * height * 4 bytes).
        std::vector<std::uint8_t> pixels;
        ImageFormat source_format = ImageFormat::Unknown;

        bool valid() const {
            return width > 0 && height > 0 &&
                   pixels.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
        }
    };

    struct ExifEntry {
        std::string group;
        std::uint16_t tag_id = 0;
        std::string key;
        std::string label;
        std::string value;
    };

    struct ExifData {
        bool has_exif = false;
        std::string format;
        std::vector<ExifEntry> entries;
    };

    struct EncodeOptions {
        ImageFormat format = ImageFormat::Png;
        int quality = 92;
        bool preserve_metadata = false;
    };

    struct ColorRgba {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint8_t a = 0;
    };

    template <typename T>
    struct Result {
        bool ok = false;
        std::string error_code;
        std::string error_message;
        std::optional<T> value_opt;

        static Result<T> success(T val) {
            Result<T> res;
            res.ok = true;
            res.value_opt = std::move(val);
            return res;
        }

        static Result<T> failure(std::string code, std::string message) {
            Result<T> res;
            res.ok = false;
            res.error_code = std::move(code);
            res.error_message = std::move(message);
            return res;
        }
    };

} // namespace imgarr::image
