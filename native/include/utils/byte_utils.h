#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace imgarr::utils {

    /// Read an unsigned 16-bit integer from a byte span at the given offset.
    /// Returns 0 if offset is out of range.
    std::uint16_t read_u16(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian);

    /// Read an unsigned 32-bit integer from a byte span at the given offset.
    /// Returns 0 if offset is out of range.
    std::uint32_t read_u32(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian);

    /// Read a signed 32-bit integer from a byte span at the given offset.
    /// Returns 0 if offset is out of range.
    std::int32_t read_i32(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian);

    /// Read an ASCII string slice trimmed at the first null byte.
    std::string read_ascii(std::span<const std::uint8_t> data, std::size_t offset, std::size_t length);

    /// Read entire binary file into memory. Returns empty vector on failure.
    bool read_file_bytes(const std::string &path, std::vector<std::uint8_t> &out_bytes, std::string &out_error);

    /// Atomically write bytes to a file path via a temporary sibling file.
    bool write_file_bytes(const std::string &path, std::span<const std::uint8_t> data, std::string &out_error);

    /// Encode binary bytes as standard Base64 string.
    std::string base64_encode(std::span<const std::uint8_t> data);

    /// Compute big-endian CRC32 (used for PNG chunk CRCs).
    std::uint32_t crc32_png(std::span<const std::uint8_t> data);

} // namespace imgarr::utils
