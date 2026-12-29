#pragma once

#include "image/image_types.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace imgarr::image {

    /// Detect image format by inspecting magic bytes, falling back to Unknown.
    ImageFormat detect_format_from_bytes(std::span<const std::uint8_t> data);

    /// Decode an image file from disk into an RGBA8888 image buffer.
    Result<RgbaImage> decode_image_file(const std::string &path);

    /// Decode encoded image bytes (PNG, JPEG, WebP, TIFF) into RGBA8888.
    Result<RgbaImage> decode_image_bytes(std::span<const std::uint8_t> data);

    /// Encode an RGBA8888 image into PNG, JPEG, or WebP bytes.
    Result<std::vector<std::uint8_t>> encode_image_bytes(const RgbaImage &image, const EncodeOptions &options);

    /// Encode an RGBA8888 image and write it to disk.
    Result<bool> encode_image_file(const RgbaImage &image, const std::string &path, const EncodeOptions &options);

    /// Produce a downscaled RGBA preview copy while strictly preserving aspect ratio.
    RgbaImage create_preview_image(const RgbaImage &source, int max_dimension);

} // namespace imgarr::image
