#include "utils/byte_utils.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>

namespace imgarr::utils {

    namespace {

        const std::array<std::uint32_t, 256> &get_crc32_table() {
            static const std::array<std::uint32_t, 256> TABLE = []() {
                std::array<std::uint32_t, 256> tbl{};
                for (std::uint32_t i = 0; i < 256; ++i) {
                    std::uint32_t c = i;
                    for (int k = 0; k < 8; ++k) {
                        if (c & 1U) {
                            c = 0xEDB88320U ^ (c >> 1U);
                        } else {
                            c >>= 1U;
                        }
                    }
                    tbl[i] = c;
                }
                return tbl;
            }();
            return TABLE;
        }

    } // namespace

    std::uint16_t read_u16(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian) {
        if (offset + 2 > data.size()) {
            return 0;
        }
        if (little_endian) {
            return static_cast<std::uint16_t>(data[offset]) |
                   static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[offset + 1]) << 8U);
        }
        return static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[offset]) << 8U) |
               static_cast<std::uint16_t>(data[offset + 1]);
    }

    std::uint32_t read_u32(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian) {
        if (offset + 4 > data.size()) {
            return 0;
        }
        if (little_endian) {
            return static_cast<std::uint32_t>(data[offset]) |
                   (static_cast<std::uint32_t>(data[offset + 1]) << 8U) |
                   (static_cast<std::uint32_t>(data[offset + 2]) << 16U) |
                   (static_cast<std::uint32_t>(data[offset + 3]) << 24U);
        }
        return (static_cast<std::uint32_t>(data[offset]) << 24U) |
               (static_cast<std::uint32_t>(data[offset + 1]) << 16U) |
               (static_cast<std::uint32_t>(data[offset + 2]) << 8U) |
               static_cast<std::uint32_t>(data[offset + 3]);
    }

    std::int32_t read_i32(std::span<const std::uint8_t> data, std::size_t offset, bool little_endian) {
        return static_cast<std::int32_t>(read_u32(data, offset, little_endian));
    }

    std::string read_ascii(std::span<const std::uint8_t> data, std::size_t offset, std::size_t length) {
        if (offset >= data.size()) {
            return {};
        }
        const std::size_t end = std::min(data.size(), offset + length);
        std::string result;
        result.reserve(end - offset);
        for (std::size_t i = offset; i < end; ++i) {
            if (data[i] == 0) {
                break;
            }
            const unsigned char ch = data[i];
            if (ch >= 0x20 && ch <= 0x7E) {
                result.push_back(static_cast<char>(ch));
            }
        }
        while (!result.empty() && result.back() == ' ') {
            result.pop_back();
        }
        return result;
    }

    bool read_file_bytes(const std::string &path, std::vector<std::uint8_t> &out_bytes, std::string &out_error) {
        std::ifstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            out_error = "无法打开文件: " + path;
            return false;
        }
        const std::streamsize size = file.tellg();
        if (size < 0) {
            out_error = "无法读取文件大小: " + path;
            return false;
        }
        file.seekg(0, std::ios::beg);
        out_bytes.resize(static_cast<std::size_t>(size));
        if (size > 0 && !file.read(reinterpret_cast<char *>(out_bytes.data()), size)) {
            out_error = "读取文件内容失败: " + path;
            out_bytes.clear();
            return false;
        }
        return true;
    }

    bool write_file_bytes(const std::string &path, std::span<const std::uint8_t> data, std::string &out_error) {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path target_path = fs::u8path(path);
        const fs::path parent_dir = target_path.parent_path();
        if (!parent_dir.empty() && !fs::exists(parent_dir, ec)) {
            fs::create_directories(parent_dir, ec);
            if (ec) {
                out_error = "无法创建输出目录: " + ec.message();
                return false;
            }
        }

        const auto tmp_path = fs::u8path(path + ".tmp_imgarr");
        {
            std::ofstream file(tmp_path, std::ios::binary | std::ios::trunc);
            if (!file.is_open()) {
                out_error = "无法写入临时文件: " + path + ".tmp_imgarr";
                return false;
            }
            if (!data.empty()) {
                file.write(reinterpret_cast<const char *>(data.data()),
                           static_cast<std::streamsize>(data.size()));
            }
            file.flush();
            if (!file.good()) {
                out_error = "写入文件数据失败: " + path + ".tmp_imgarr";
                file.close();
                fs::remove(tmp_path, ec);
                return false;
            }
        }

        fs::rename(tmp_path, target_path, ec);
        if (ec) {
            // Fallback for cross-device or overwrite issues
            fs::remove(target_path, ec);
            ec.clear();
            fs::rename(tmp_path, target_path, ec);
            if (ec) {
                fs::remove(tmp_path, ec);
                out_error = "替换目标文件失败: " + ec.message();
                return false;
            }
        }
        return true;
    }

    std::string base64_encode(std::span<const std::uint8_t> data) {
        static constexpr char ALPHABET[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve(((data.size() + 2) / 3) * 4);

        std::size_t i = 0;
        while (i + 3 <= data.size()) {
            const std::uint32_t triple = (static_cast<std::uint32_t>(data[i]) << 16U) |
                                         (static_cast<std::uint32_t>(data[i + 1]) << 8U) |
                                         static_cast<std::uint32_t>(data[i + 2]);
            out.push_back(ALPHABET[(triple >> 18U) & 0x3FU]);
            out.push_back(ALPHABET[(triple >> 12U) & 0x3FU]);
            out.push_back(ALPHABET[(triple >> 6U) & 0x3FU]);
            out.push_back(ALPHABET[triple & 0x3FU]);
            i += 3;
        }

        if (i < data.size()) {
            std::uint32_t triple = static_cast<std::uint32_t>(data[i]) << 16U;
            if (i + 1 < data.size()) {
                triple |= static_cast<std::uint32_t>(data[i + 1]) << 8U;
            }
            out.push_back(ALPHABET[(triple >> 18U) & 0x3FU]);
            out.push_back(ALPHABET[(triple >> 12U) & 0x3FU]);
            if (i + 1 < data.size()) {
                out.push_back(ALPHABET[(triple >> 6U) & 0x3FU]);
            } else {
                out.push_back('=');
            }
            out.push_back('=');
        }
        return out;
    }

    std::uint32_t crc32_png(std::span<const std::uint8_t> data) {
        const auto &table = get_crc32_table();
        std::uint32_t crc = 0xFFFFFFFFU;
        for (const std::uint8_t byte : data) {
            crc = table[(crc ^ byte) & 0xFFU] ^ (crc >> 8U);
        }
        return crc ^ 0xFFFFFFFFU;
    }

} // namespace imgarr::utils
