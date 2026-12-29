#pragma once

#include "image/image_types.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace imgarr::image {

    /// Parse EXIF metadata entries from encoded image bytes (JPEG, PNG, WebP).
    ExifData read_exif_from_bytes(std::span<const std::uint8_t> data);

    /// Read EXIF metadata entries from an image file on disk.
    Result<ExifData> read_exif_from_file(const std::string &path);

    /// Remove EXIF and auxiliary metadata segments losslessly where supported (JPEG/PNG/WebP).
    Result<std::vector<std::uint8_t>> strip_exif_from_bytes(std::span<const std::uint8_t> data);

} // namespace imgarr::image
