#include "utils/path_utils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace imgarr::utils {

    std::string get_lower_extension(const std::string &path) {
        std::string ext = std::filesystem::u8path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return ext;
    }

    std::string get_filename(const std::string &path) {
        const auto name = std::filesystem::u8path(path).filename().u8string();
        return {reinterpret_cast<const char *>(name.data()), name.size()};
    }

    image::ImageFormat detect_format_from_extension(const std::string &path) {
        const std::string ext = get_lower_extension(path);
        if (ext == ".png") {
            return image::ImageFormat::Png;
        }
        if (ext == ".jpg" || ext == ".jpeg" || ext == ".jpe") {
            return image::ImageFormat::Jpeg;
        }
        if (ext == ".webp") {
            return image::ImageFormat::Webp;
        }
        if (ext == ".tif" || ext == ".tiff") {
            return image::ImageFormat::Tiff;
        }
        return image::ImageFormat::Unknown;
    }

    std::string format_to_string(image::ImageFormat format) {
        switch (format) {
        case image::ImageFormat::Png:
            return "png";
        case image::ImageFormat::Jpeg:
            return "jpeg";
        case image::ImageFormat::Webp:
            return "webp";
        case image::ImageFormat::Tiff:
            return "tiff";
        default:
            return "unknown";
        }
    }

    image::ImageFormat parse_format_string(const std::string &format_str) {
        std::string lower = format_str;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        if (lower == "png") {
            return image::ImageFormat::Png;
        }
        if (lower == "jpeg" || lower == "jpg") {
            return image::ImageFormat::Jpeg;
        }
        if (lower == "webp") {
            return image::ImageFormat::Webp;
        }
        if (lower == "tiff" || lower == "tif") {
            return image::ImageFormat::Tiff;
        }
        return image::ImageFormat::Unknown;
    }

    std::string format_to_mime(image::ImageFormat format) {
        switch (format) {
        case image::ImageFormat::Png:
            return "image/png";
        case image::ImageFormat::Jpeg:
            return "image/jpeg";
        case image::ImageFormat::Webp:
            return "image/webp";
        case image::ImageFormat::Tiff:
            return "image/tiff";
        default:
            return "application/octet-stream";
        }
    }

} // namespace imgarr::utils
