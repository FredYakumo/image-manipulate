#include "image/exif_service.h"

#include "image/image_codec.h"
#include "utils/byte_utils.h"
#include "utils/path_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <unordered_map>

namespace imgarr::image {

    namespace {

        struct TagMeta {
            const char *key;
            const char *label;
        };

        const TagMeta *lookup_tag_meta(const std::string &group, std::uint16_t tag_id) {
            static const std::unordered_map<std::uint16_t, TagMeta> IFD0_TAGS = {
                {0x010E, {"ImageDescription", "图像描述"}},
                {0x010F, {"Make", "相机品牌"}},
                {0x0110, {"Model", "相机型号"}},
                {0x0112, {"Orientation", "图像方向"}},
                {0x011A, {"XResolution", "水平分辨率"}},
                {0x011B, {"YResolution", "垂直分辨率"}},
                {0x0128, {"ResolutionUnit", "分辨率单位"}},
                {0x0131, {"Software", "软件"}},
                {0x0132, {"DateTime", "修改时间"}},
                {0x013B, {"Artist", "作者"}},
                {0x8298, {"Copyright", "版权信息"}},
            };
            static const std::unordered_map<std::uint16_t, TagMeta> EXIF_TAGS = {
                {0x829A, {"ExposureTime", "快门速度"}},
                {0x829D, {"FNumber", "光圈"}},
                {0x8827, {"ISOSpeedRatings", "ISO 感光度"}},
                {0x9000, {"ExifVersion", "EXIF 版本"}},
                {0x9003, {"DateTimeOriginal", "拍摄时间"}},
                {0x9004, {"DateTimeDigitized", "数字化时间"}},
                {0x9201, {"ShutterSpeedValue", "快门值"}},
                {0x9202, {"ApertureValue", "光圈值"}},
                {0x9204, {"ExposureBiasValue", "曝光补偿"}},
                {0x9207, {"MeteringMode", "测光模式"}},
                {0x9209, {"Flash", "闪光灯"}},
                {0x920A, {"FocalLength", "焦距"}},
                {0xA001, {"ColorSpace", "色彩空间"}},
                {0xA002, {"PixelXDimension", "像素宽度"}},
                {0xA003, {"PixelYDimension", "像素高度"}},
                {0xA405, {"FocalLengthIn35mmFilm", "等效 35mm 焦距"}},
                {0xA433, {"LensMake", "镜头品牌"}},
                {0xA434, {"LensModel", "镜头型号"}},
            };
            static const std::unordered_map<std::uint16_t, TagMeta> GPS_TAGS = {
                {0x0001, {"GPSLatitudeRef", "纬度方向"}},
                {0x0002, {"GPSLatitude", "纬度"}},
                {0x0003, {"GPSLongitudeRef", "经度方向"}},
                {0x0004, {"GPSLongitude", "经度"}},
                {0x0005, {"GPSAltitudeRef", "海拔基准"}},
                {0x0006, {"GPSAltitude", "海拔"}},
                {0x001D, {"GPSDateStamp", "GPS 日期"}},
            };

            const auto *table = &IFD0_TAGS;
            if (group == "EXIF") {
                table = &EXIF_TAGS;
            } else if (group == "GPS") {
                table = &GPS_TAGS;
            }
            const auto it = table->find(tag_id);
            return it == table->end() ? nullptr : &it->second;
        }

        std::size_t tiff_type_size(std::uint16_t type) {
            switch (type) {
            case 1: // BYTE
            case 2: // ASCII
            case 6: // SBYTE
            case 7: // UNDEFINED
                return 1;
            case 3: // SHORT
            case 8: // SSHORT
                return 2;
            case 4: // LONG
            case 9: // SLONG
            case 11: // FLOAT
                return 4;
            case 5: // RATIONAL
            case 10: // SRATIONAL
            case 12: // DOUBLE
                return 8;
            default:
                return 0;
            }
        }

        std::string format_rational(std::uint32_t num, std::uint32_t den, std::uint16_t tag_id, const std::string &group) {
            if (den == 0) {
                return std::to_string(num);
            }
            if (group == "EXIF" && tag_id == 0x829A) { // ExposureTime
                if (num == 0) {
                    return "0s";
                }
                if (num < den) {
                    return "1/" + std::to_string(static_cast<std::uint64_t>(std::llround(static_cast<double>(den) / num))) + "s";
                }
            }
            char buf[64]{};
            const double val = static_cast<double>(num) / static_cast<double>(den);
            if (group == "EXIF" && tag_id == 0x829D) { // FNumber
                std::snprintf(buf, sizeof(buf), "f/%.1f", val);
                return buf;
            }
            if (group == "EXIF" && tag_id == 0x920A) { // FocalLength
                std::snprintf(buf, sizeof(buf), "%.1f mm", val);
                return buf;
            }
            std::snprintf(buf, sizeof(buf), "%.4g", val);
            return buf;
        }

        std::string format_entry_value(std::span<const std::uint8_t> tiff, bool le, const std::string &group,
                                       std::uint16_t tag_id, std::uint16_t type, std::uint32_t count,
                                       std::size_t entry_offset) {
            const std::size_t unit = tiff_type_size(type);
            if (unit == 0 || count == 0) {
                return {};
            }
            const std::size_t total_size = unit * count;
            const std::size_t value_offset = (total_size <= 4) ? (entry_offset + 8) : utils::read_u32(tiff, entry_offset + 8, le);
            if (value_offset + total_size > tiff.size()) {
                return {};
            }

            if (type == 2) { // ASCII
                return utils::read_ascii(tiff, value_offset, count);
            }
            if (type == 3 && count == 1) { // SHORT
                const std::uint16_t v = utils::read_u16(tiff, value_offset, le);
                if (group == "IFD0" && tag_id == 0x0112) {
                    return std::to_string(v);
                }
                if (group == "EXIF" && tag_id == 0xA001) {
                    return v == 1 ? "sRGB" : (v == 0xFFFF ? "Uncalibrated" : std::to_string(v));
                }
                return std::to_string(v);
            }
            if (type == 4 && count == 1) { // LONG
                return std::to_string(utils::read_u32(tiff, value_offset, le));
            }
            if (type == 5) { // RATIONAL
                if (count == 1) {
                    const auto num = utils::read_u32(tiff, value_offset, le);
                    const auto den = utils::read_u32(tiff, value_offset + 4, le);
                    return format_rational(num, den, tag_id, group);
                }
                if (group == "GPS" && (tag_id == 0x0002 || tag_id == 0x0004) && count >= 3) {
                    auto read_rat = [&](std::size_t idx) -> double {
                        const auto n = utils::read_u32(tiff, value_offset + idx * 8, le);
                        const auto d = utils::read_u32(tiff, value_offset + idx * 8 + 4, le);
                        return d == 0 ? 0.0 : static_cast<double>(n) / static_cast<double>(d);
                    };
                    char buf[96]{};
                    std::snprintf(buf, sizeof(buf), "%.0f° %.0f' %.2f\"", read_rat(0), read_rat(1), read_rat(2));
                    return buf;
                }
            }
            if (type == 10 && count == 1) { // SRATIONAL
                const auto num = utils::read_i32(tiff, value_offset, le);
                const auto den = utils::read_i32(tiff, value_offset + 4, le);
                if (den != 0) {
                    char buf[64]{};
                    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(num) / static_cast<double>(den));
                    return buf;
                }
            }
            if (type == 7 && count <= 16) { // UNDEFINED (e.g. ExifVersion)
                return utils::read_ascii(tiff, value_offset, count);
            }
            return {};
        }

        void parse_ifd(std::span<const std::uint8_t> tiff, bool le, std::size_t ifd_offset, const std::string &group,
                       int depth, ExifData &out_exif) {
            if (depth > 3 || ifd_offset + 2 > tiff.size()) {
                return;
            }
            const std::uint16_t entry_count = utils::read_u16(tiff, ifd_offset, le);
            std::size_t cursor = ifd_offset + 2;

            for (std::uint16_t i = 0; i < entry_count; ++i) {
                if (cursor + 12 > tiff.size()) {
                    break;
                }
                const std::uint16_t tag_id = utils::read_u16(tiff, cursor, le);
                const std::uint16_t type = utils::read_u16(tiff, cursor + 2, le);
                const std::uint32_t count = utils::read_u32(tiff, cursor + 4, le);

                if (group == "IFD0" && tag_id == 0x8769) {
                    const std::uint32_t sub_offset = utils::read_u32(tiff, cursor + 8, le);
                    parse_ifd(tiff, le, sub_offset, "EXIF", depth + 1, out_exif);
                } else if (group == "IFD0" && tag_id == 0x8825) {
                    const std::uint32_t gps_offset = utils::read_u32(tiff, cursor + 8, le);
                    parse_ifd(tiff, le, gps_offset, "GPS", depth + 1, out_exif);
                } else {
                    const std::string val = format_entry_value(tiff, le, group, tag_id, type, count, cursor);
                    if (!val.empty()) {
                        const TagMeta *meta = lookup_tag_meta(group, tag_id);
                        ExifEntry entry;
                        entry.group = group;
                        entry.tag_id = tag_id;
                        if (meta) {
                            entry.key = meta->key;
                            entry.label = meta->label;
                        } else {
                            char hex_buf[16]{};
                            std::snprintf(hex_buf, sizeof(hex_buf), "0x%04X", tag_id);
                            entry.key = hex_buf;
                            entry.label = hex_buf;
                        }
                        entry.value = val;
                        out_exif.entries.push_back(std::move(entry));
                    }
                }
                cursor += 12;
            }
        }

        void parse_tiff_exif_block(std::span<const std::uint8_t> tiff, ExifData &out_exif) {
            if (tiff.size() < 8) {
                return;
            }
            bool little_endian = false;
            if (tiff[0] == 'I' && tiff[1] == 'I') {
                little_endian = true;
            } else if (tiff[0] == 'M' && tiff[1] == 'M') {
                little_endian = false;
            } else {
                return;
            }
            if (utils::read_u16(tiff, 2, little_endian) != 42) {
                return;
            }
            const std::uint32_t ifd0_offset = utils::read_u32(tiff, 4, little_endian);
            parse_ifd(tiff, little_endian, ifd0_offset, "IFD0", 0, out_exif);
            if (!out_exif.entries.empty()) {
                out_exif.has_exif = true;
            }
        }

        ExifData parse_jpeg_exif(std::span<const std::uint8_t> data) {
            ExifData exif;
            exif.format = "jpeg";
            if (data.size() < 4 || data[0] != 0xFF || data[1] != 0xD8) {
                return exif;
            }
            std::size_t pos = 2;
            while (pos + 4 <= data.size()) {
                if (data[pos] != 0xFF) {
                    break;
                }
                const std::uint8_t marker = data[pos + 1];
                if (marker == 0xDA || marker == 0xD9) { // SOS or EOI
                    break;
                }
                if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) {
                    pos += 2;
                    continue;
                }
                const std::uint16_t seg_len = utils::read_u16(data, pos + 2, false);
                if (seg_len < 2 || pos + 2 + seg_len > data.size()) {
                    break;
                }
                if (marker == 0xE1 && seg_len >= 8) { // APP1
                    const std::span<const std::uint8_t> payload = data.subspan(pos + 4, seg_len - 2);
                    if (payload.size() >= 6 && std::memcmp(payload.data(), "Exif\0\0", 6) == 0) {
                        parse_tiff_exif_block(payload.subspan(6), exif);
                        exif.has_exif = true;
                        break;
                    }
                }
                pos += 2 + seg_len;
            }
            return exif;
        }

        ExifData parse_png_exif(std::span<const std::uint8_t> data) {
            ExifData exif;
            exif.format = "png";
            if (data.size() < 8) {
                return exif;
            }
            std::size_t pos = 8;
            while (pos + 12 <= data.size()) {
                const std::uint32_t len = utils::read_u32(data, pos, false);
                if (pos + 12 + len > data.size()) {
                    break;
                }
                const char *type = reinterpret_cast<const char *>(data.data() + pos + 4);
                const std::span<const std::uint8_t> payload = data.subspan(pos + 8, len);

                if (std::memcmp(type, "eXIf", 4) == 0) {
                    parse_tiff_exif_block(payload, exif);
                    exif.has_exif = true;
                } else if (std::memcmp(type, "tEXt", 4) == 0) {
                    const auto nul = std::find(payload.begin(), payload.end(), 0);
                    if (nul != payload.end()) {
                        const std::size_t key_len = static_cast<std::size_t>(nul - payload.begin());
                        const std::string key(reinterpret_cast<const char *>(payload.data()), key_len);
                        const std::size_t val_offset = key_len + 1;
                        const std::string val(reinterpret_cast<const char *>(payload.data() + val_offset),
                                              payload.size() - val_offset);
                        if (!key.empty() && !val.empty()) {
                            exif.has_exif = true;
                            exif.entries.push_back(ExifEntry{
                                .group = "PNG",
                                .tag_id = 0,
                                .key = key,
                                .label = key,
                                .value = val,
                            });
                        }
                    }
                } else if (std::memcmp(type, "IEND", 4) == 0) {
                    break;
                }
                pos += 12 + len;
            }
            return exif;
        }

        ExifData parse_webp_exif(std::span<const std::uint8_t> data) {
            ExifData exif;
            exif.format = "webp";
            if (data.size() < 12) {
                return exif;
            }
            std::size_t pos = 12;
            while (pos + 8 <= data.size()) {
                const char *fourcc = reinterpret_cast<const char *>(data.data() + pos);
                const std::uint32_t size = utils::read_u32(data, pos + 4, true);
                if (pos + 8 + size > data.size()) {
                    break;
                }
                if (std::memcmp(fourcc, "EXIF", 4) == 0) {
                    std::span<const std::uint8_t> payload = data.subspan(pos + 8, size);
                    if (payload.size() >= 6 && std::memcmp(payload.data(), "Exif\0\0", 6) == 0) {
                        payload = payload.subspan(6);
                    }
                    parse_tiff_exif_block(payload, exif);
                    exif.has_exif = true;
                }
                pos += 8 + size + (size & 1U);
            }
            return exif;
        }

        Result<std::vector<std::uint8_t>> strip_jpeg_metadata(std::span<const std::uint8_t> data) {
            if (data.size() < 4 || data[0] != 0xFF || data[1] != 0xD8) {
                return Result<std::vector<std::uint8_t>>::failure("INVALID_JPEG", "不是有效的 JPEG 文件");
            }
            std::vector<std::uint8_t> out;
            out.reserve(data.size());
            out.push_back(0xFF);
            out.push_back(0xD8);

            std::size_t pos = 2;
            while (pos + 2 <= data.size()) {
                if (data[pos] != 0xFF) {
                    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos), data.end());
                    break;
                }
                const std::uint8_t marker = data[pos + 1];
                if (marker == 0xDA) { // Start of Scan: copy rest verbatim
                    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos), data.end());
                    break;
                }
                if (marker == 0xD9) { // EOI
                    out.push_back(0xFF);
                    out.push_back(0xD9);
                    break;
                }
                if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) {
                    out.push_back(data[pos]);
                    out.push_back(data[pos + 1]);
                    pos += 2;
                    continue;
                }
                if (pos + 4 > data.size()) {
                    break;
                }
                const std::uint16_t seg_len = utils::read_u16(data, pos + 2, false);
                if (seg_len < 2 || pos + 2 + seg_len > data.size()) {
                    return Result<std::vector<std::uint8_t>>::failure("CORRUPT_JPEG", "JPEG 元数据段损坏");
                }

                // Drop APP1 (EXIF/XMP), APP2 (ICC/FlashPix), APP13 (IPTC/Photoshop), APP14, COM
                const bool drop = (marker == 0xE1 || marker == 0xE2 || marker == 0xED || marker == 0xFE);
                if (!drop) {
                    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
                               data.begin() + static_cast<std::ptrdiff_t>(pos + 2 + seg_len));
                }
                pos += 2 + seg_len;
            }
            return Result<std::vector<std::uint8_t>>::success(std::move(out));
        }

        Result<std::vector<std::uint8_t>> strip_png_metadata(std::span<const std::uint8_t> data) {
            if (data.size() < 8) {
                return Result<std::vector<std::uint8_t>>::failure("INVALID_PNG", "不是有效的 PNG 文件");
            }
            std::vector<std::uint8_t> out;
            out.reserve(data.size());
            out.insert(out.end(), data.begin(), data.begin() + 8);

            std::size_t pos = 8;
            while (pos + 12 <= data.size()) {
                const std::uint32_t len = utils::read_u32(data, pos, false);
                const std::size_t total = 12 + static_cast<std::size_t>(len);
                if (pos + total > data.size()) {
                    return Result<std::vector<std::uint8_t>>::failure("CORRUPT_PNG", "PNG 数据块损坏");
                }
                const char *type = reinterpret_cast<const char *>(data.data() + pos + 4);
                const bool drop = (std::memcmp(type, "eXIf", 4) == 0 || std::memcmp(type, "tEXt", 4) == 0 ||
                                   std::memcmp(type, "iTXt", 4) == 0 || std::memcmp(type, "zTXt", 4) == 0 ||
                                   std::memcmp(type, "tIME", 4) == 0);
                if (!drop) {
                    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
                               data.begin() + static_cast<std::ptrdiff_t>(pos + total));
                }
                pos += total;
                if (std::memcmp(type, "IEND", 4) == 0) {
                    break;
                }
            }
            return Result<std::vector<std::uint8_t>>::success(std::move(out));
        }

        Result<std::vector<std::uint8_t>> strip_webp_metadata(std::span<const std::uint8_t> data) {
            if (data.size() < 12) {
                return Result<std::vector<std::uint8_t>>::failure("INVALID_WEBP", "不是有效的 WebP 文件");
            }
            std::vector<std::uint8_t> chunks;
            chunks.reserve(data.size());

            std::size_t pos = 12;
            while (pos + 8 <= data.size()) {
                const char *fourcc = reinterpret_cast<const char *>(data.data() + pos);
                const std::uint32_t size = utils::read_u32(data, pos + 4, true);
                const std::size_t padded = 8 + static_cast<std::size_t>(size) + (size & 1U);
                if (pos + padded > data.size()) {
                    break;
                }
                const bool drop = (std::memcmp(fourcc, "EXIF", 4) == 0 || std::memcmp(fourcc, "XMP ", 4) == 0);
                if (!drop) {
                    const std::size_t chunk_start = chunks.size();
                    chunks.insert(chunks.end(), data.begin() + static_cast<std::ptrdiff_t>(pos),
                                  data.begin() + static_cast<std::ptrdiff_t>(pos + padded));
                    // Clear EXIF/XMP flags inside VP8X header if present
                    if (std::memcmp(fourcc, "VP8X", 4) == 0 && size >= 4) {
                        chunks[chunk_start + 8] &= static_cast<std::uint8_t>(~(0x08U | 0x04U));
                    }
                }
                pos += padded;
            }

            std::vector<std::uint8_t> out;
            out.reserve(12 + chunks.size());
            out.insert(out.end(), {'R', 'I', 'F', 'F'});
            const std::uint32_t riff_size = static_cast<std::uint32_t>(4 + chunks.size());
            out.push_back(static_cast<std::uint8_t>(riff_size & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((riff_size >> 8U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((riff_size >> 16U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((riff_size >> 24U) & 0xFFU));
            out.insert(out.end(), {'W', 'E', 'B', 'P'});
            out.insert(out.end(), chunks.begin(), chunks.end());
            return Result<std::vector<std::uint8_t>>::success(std::move(out));
        }

    } // namespace

    ExifData read_exif_from_bytes(std::span<const std::uint8_t> data) {
        const ImageFormat fmt = detect_format_from_bytes(data);
        switch (fmt) {
        case ImageFormat::Jpeg:
            return parse_jpeg_exif(data);
        case ImageFormat::Png:
            return parse_png_exif(data);
        case ImageFormat::Webp:
            return parse_webp_exif(data);
        case ImageFormat::Tiff: {
            ExifData exif;
            exif.format = "tiff";
            parse_tiff_exif_block(data, exif);
            return exif;
        }
        default:
            return ExifData{};
        }
    }

    Result<ExifData> read_exif_from_file(const std::string &path) {
        std::vector<std::uint8_t> bytes;
        std::string err;
        if (!utils::read_file_bytes(path, bytes, err)) {
            return Result<ExifData>::failure("FILE_READ_FAILED", err);
        }
        return Result<ExifData>::success(read_exif_from_bytes(bytes));
    }

    Result<std::vector<std::uint8_t>> strip_exif_from_bytes(std::span<const std::uint8_t> data) {
        const ImageFormat fmt = detect_format_from_bytes(data);
        switch (fmt) {
        case ImageFormat::Jpeg:
            return strip_jpeg_metadata(data);
        case ImageFormat::Png:
            return strip_png_metadata(data);
        case ImageFormat::Webp:
            return strip_webp_metadata(data);
        default:
            return Result<std::vector<std::uint8_t>>::failure("UNSUPPORTED_EXIF_STRIP", "当前格式暂不支持无损清除 EXIF");
        }
    }

} // namespace imgarr::image
