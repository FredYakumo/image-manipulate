#pragma once

#include "image/image_types.h"

#include <string>

namespace imgarr::utils {

    /// Extract lowercase file extension including leading dot (e.g. ".png").
    /// Returns empty string when the path has no extension.
    std::string get_lower_extension(const std::string &path);

    /// Extract base filename (without parent directory) from a filesystem path.
    std::string get_filename(const std::string &path);

    /// Infer image format from a filesystem path extension.
    image::ImageFormat detect_format_from_extension(const std::string &path);

    /// Convert ImageFormat enum to lowercase extension string (e.g. "png").
    std::string format_to_string(image::ImageFormat format);

    /// Parse ImageFormat from lowercase format string ("png", "jpeg", "jpg", "webp", "tiff").
    image::ImageFormat parse_format_string(const std::string &format_str);

    /// Return MIME type for an image format string.
    std::string format_to_mime(image::ImageFormat format);

} // namespace imgarr::utils
