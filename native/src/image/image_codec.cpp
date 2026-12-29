#include "image/image_codec.h"

#include "utils/byte_utils.h"
#include "utils/math_utils.h"
#include "utils/path_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <jpeglib.h>
#include <png.h>
#include <setjmp.h>
#include <tiffio.h>
#include <webp/decode.h>
#include <webp/encode.h>

namespace imgarr::image {

    namespace {

        // --- PNG memory reading/writing helpers ---
        struct PngReadState {
            std::span<const std::uint8_t> data;
            std::size_t offset = 0;
        };

        void png_read_callback(png_structp png_ptr, png_bytep out_bytes, png_size_t byte_count) {
            auto *state = static_cast<PngReadState *>(png_get_io_ptr(png_ptr));
            if (state->offset + byte_count > state->data.size()) {
                png_error(png_ptr, "Truncated PNG data");
                return;
            }
            std::memcpy(out_bytes, state->data.data() + state->offset, byte_count);
            state->offset += byte_count;
        }

        void png_write_callback(png_structp png_ptr, png_bytep data, png_size_t length) {
            auto *out = static_cast<std::vector<std::uint8_t> *>(png_get_io_ptr(png_ptr));
            out->insert(out->end(), data, data + length);
        }

        void png_flush_callback(png_structp) {}

        // --- JPEG error manager ---
        struct JpegErrorMgr {
            jpeg_error_mgr pub;
            jmp_buf jump_buffer;
            char message[JMSG_LENGTH_MAX]{};
        };

        void jpeg_error_exit(j_common_ptr cinfo) {
            auto *err = reinterpret_cast<JpegErrorMgr *>(cinfo->err);
            (*cinfo->err->format_message)(cinfo, err->message);
            longjmp(err->jump_buffer, 1);
        }

        Result<RgbaImage> decode_png(std::span<const std::uint8_t> data) {
            if (data.size() < 8 || png_sig_cmp(data.data(), 0, 8) != 0) {
                return Result<RgbaImage>::failure("INVALID_PNG", "不是有效的 PNG 文件");
            }

            png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png_ptr) {
                return Result<RgbaImage>::failure("PNG_INIT_FAILED", "初始化 PNG 解码器失败");
            }
            png_infop info_ptr = png_create_info_struct(png_ptr);
            if (!info_ptr) {
                png_destroy_read_struct(&png_ptr, nullptr, nullptr);
                return Result<RgbaImage>::failure("PNG_INIT_FAILED", "初始化 PNG 信息结构失败");
            }

            if (setjmp(png_jmpbuf(png_ptr))) {
                png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
                return Result<RgbaImage>::failure("PNG_DECODE_FAILED", "PNG 解码失败");
            }

            PngReadState state{data, 0};
            png_set_read_fn(png_ptr, &state, png_read_callback);
            png_read_info(png_ptr, info_ptr);

            const png_uint_32 width = png_get_image_width(png_ptr, info_ptr);
            const png_uint_32 height = png_get_image_height(png_ptr, info_ptr);
            const png_byte color_type = png_get_color_type(png_ptr, info_ptr);
            const png_byte bit_depth = png_get_bit_depth(png_ptr, info_ptr);

            if (bit_depth == 16) {
                png_set_strip_16(png_ptr);
            }
            if (color_type == PNG_COLOR_TYPE_PALETTE) {
                png_set_palette_to_rgb(png_ptr);
            }
            if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
                png_set_expand_gray_1_2_4_to_8(png_ptr);
            }
            if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS)) {
                png_set_tRNS_to_alpha(png_ptr);
            }
            if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
                color_type == PNG_COLOR_TYPE_PALETTE) {
                png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
            }
            if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
                png_set_gray_to_rgb(png_ptr);
            }

            png_read_update_info(png_ptr, info_ptr);

            RgbaImage img;
            img.width = static_cast<int>(width);
            img.height = static_cast<int>(height);
            img.source_format = ImageFormat::Png;
            img.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);

            std::vector<png_bytep> row_ptrs(height);
            for (png_uint_32 y = 0; y < height; ++y) {
                row_ptrs[y] = img.pixels.data() + static_cast<std::size_t>(y) * width * 4;
            }
            png_read_image(png_ptr, row_ptrs.data());
            png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);

            return Result<RgbaImage>::success(std::move(img));
        }

        Result<RgbaImage> decode_jpeg(std::span<const std::uint8_t> data) {
            jpeg_decompress_struct cinfo{};
            JpegErrorMgr jerr{};
            cinfo.err = jpeg_std_error(&jerr.pub);
            jerr.pub.error_exit = jpeg_error_exit;

            if (setjmp(jerr.jump_buffer)) {
                jpeg_destroy_decompress(&cinfo);
                return Result<RgbaImage>::failure("JPEG_DECODE_FAILED", std::string("JPEG 解码失败: ") + jerr.message);
            }

            jpeg_create_decompress(&cinfo);
            jpeg_mem_src(&cinfo, const_cast<unsigned char *>(data.data()), static_cast<unsigned long>(data.size()));
            if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
                jpeg_destroy_decompress(&cinfo);
                return Result<RgbaImage>::failure("INVALID_JPEG", "无法解析 JPEG 文件头");
            }

            cinfo.out_color_space = JCS_RGB;
            jpeg_start_decompress(&cinfo);

            const int width = static_cast<int>(cinfo.output_width);
            const int height = static_cast<int>(cinfo.output_height);
            const int row_stride = width * 3;
            std::vector<std::uint8_t> rgb_row(static_cast<std::size_t>(row_stride));

            RgbaImage img;
            img.width = width;
            img.height = height;
            img.source_format = ImageFormat::Jpeg;
            img.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);

            while (cinfo.output_scanline < cinfo.output_height) {
                JSAMPROW row_ptr = rgb_row.data();
                const int y = static_cast<int>(cinfo.output_scanline);
                jpeg_read_scanlines(&cinfo, &row_ptr, 1);

                std::uint8_t *dst = img.pixels.data() + static_cast<std::size_t>(y) * width * 4;
                for (int x = 0; x < width; ++x) {
                    dst[x * 4 + 0] = rgb_row[x * 3 + 0];
                    dst[x * 4 + 1] = rgb_row[x * 3 + 1];
                    dst[x * 4 + 2] = rgb_row[x * 3 + 2];
                    dst[x * 4 + 3] = 255;
                }
            }

            jpeg_finish_decompress(&cinfo);
            jpeg_destroy_decompress(&cinfo);
            return Result<RgbaImage>::success(std::move(img));
        }

        Result<RgbaImage> decode_webp(std::span<const std::uint8_t> data) {
            int width = 0;
            int height = 0;
            if (!WebPGetInfo(data.data(), data.size(), &width, &height) || width <= 0 || height <= 0) {
                return Result<RgbaImage>::failure("INVALID_WEBP", "不是有效的 WebP 文件");
            }

            RgbaImage img;
            img.width = width;
            img.height = height;
            img.source_format = ImageFormat::Webp;
            img.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);

            std::uint8_t *decoded = WebPDecodeRGBAInto(
                data.data(), data.size(), img.pixels.data(), img.pixels.size(), width * 4);
            if (!decoded) {
                return Result<RgbaImage>::failure("WEBP_DECODE_FAILED", "WebP 解码失败");
            }
            return Result<RgbaImage>::success(std::move(img));
        }

        Result<RgbaImage> decode_tiff_file(const std::string &path) {
            TIFF *tif = TIFFOpen(path.c_str(), "r");
            if (!tif) {
                return Result<RgbaImage>::failure("TIFF_OPEN_FAILED", "无法打开 TIFF 文件");
            }

            std::uint32_t width = 0;
            std::uint32_t height = 0;
            TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &width);
            TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &height);
            if (width == 0 || height == 0) {
                TIFFClose(tif);
                return Result<RgbaImage>::failure("INVALID_TIFF", "TIFF 图片尺寸无效");
            }

            RgbaImage img;
            img.width = static_cast<int>(width);
            img.height = static_cast<int>(height);
            img.source_format = ImageFormat::Tiff;
            std::vector<std::uint32_t> raster(static_cast<std::size_t>(width) * height);

            if (!TIFFReadRGBAImageOriented(tif, width, height, raster.data(), ORIENTATION_TOPLEFT, 0)) {
                TIFFClose(tif);
                return Result<RgbaImage>::failure("TIFF_DECODE_FAILED", "TIFF 解码失败");
            }
            TIFFClose(tif);

            img.pixels.resize(raster.size() * 4);
            for (std::size_t i = 0; i < raster.size(); ++i) {
                const std::uint32_t px = raster[i];
                img.pixels[i * 4 + 0] = static_cast<std::uint8_t>(TIFFGetR(px));
                img.pixels[i * 4 + 1] = static_cast<std::uint8_t>(TIFFGetG(px));
                img.pixels[i * 4 + 2] = static_cast<std::uint8_t>(TIFFGetB(px));
                img.pixels[i * 4 + 3] = static_cast<std::uint8_t>(TIFFGetA(px));
            }
            return Result<RgbaImage>::success(std::move(img));
        }

        Result<std::vector<std::uint8_t>> encode_png(const RgbaImage &image) {
            png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png_ptr) {
                return Result<std::vector<std::uint8_t>>::failure("PNG_INIT_FAILED", "初始化 PNG 编码器失败");
            }
            png_infop info_ptr = png_create_info_struct(png_ptr);
            if (!info_ptr) {
                png_destroy_write_struct(&png_ptr, nullptr);
                return Result<std::vector<std::uint8_t>>::failure("PNG_INIT_FAILED", "初始化 PNG 信息结构失败");
            }

            if (setjmp(png_jmpbuf(png_ptr))) {
                png_destroy_write_struct(&png_ptr, &info_ptr);
                return Result<std::vector<std::uint8_t>>::failure("PNG_ENCODE_FAILED", "PNG 编码失败");
            }

            std::vector<std::uint8_t> output;
            output.reserve(image.pixels.size() / 2);
            png_set_write_fn(png_ptr, &output, png_write_callback, png_flush_callback);
            png_set_IHDR(png_ptr, info_ptr, static_cast<png_uint_32>(image.width),
                         static_cast<png_uint_32>(image.height), 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
                         PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
            png_write_info(png_ptr, info_ptr);

            std::vector<png_bytep> row_ptrs(static_cast<std::size_t>(image.height));
            for (int y = 0; y < image.height; ++y) {
                row_ptrs[y] = const_cast<png_bytep>(image.pixels.data() + static_cast<std::size_t>(y) * image.width * 4);
            }
            png_write_image(png_ptr, row_ptrs.data());
            png_write_end(png_ptr, nullptr);
            png_destroy_write_struct(&png_ptr, &info_ptr);

            return Result<std::vector<std::uint8_t>>::success(std::move(output));
        }

        Result<std::vector<std::uint8_t>> encode_jpeg(const RgbaImage &image, int quality) {
            jpeg_compress_struct cinfo{};
            JpegErrorMgr jerr{};
            cinfo.err = jpeg_std_error(&jerr.pub);
            jerr.pub.error_exit = jpeg_error_exit;

            unsigned char *mem_buf = nullptr;
            unsigned long mem_size = 0;

            if (setjmp(jerr.jump_buffer)) {
                jpeg_destroy_compress(&cinfo);
                if (mem_buf) {
                    std::free(mem_buf);
                }
                return Result<std::vector<std::uint8_t>>::failure("JPEG_ENCODE_FAILED",
                                                                    std::string("JPEG 编码失败: ") + jerr.message);
            }

            jpeg_create_compress(&cinfo);
            jpeg_mem_dest(&cinfo, &mem_buf, &mem_size);

            cinfo.image_width = static_cast<JDIMENSION>(image.width);
            cinfo.image_height = static_cast<JDIMENSION>(image.height);
            cinfo.input_components = 3;
            cinfo.in_color_space = JCS_RGB;

            jpeg_set_defaults(&cinfo);
            jpeg_set_quality(&cinfo, std::clamp(quality, 1, 100), TRUE);
            jpeg_start_compress(&cinfo, TRUE);

            std::vector<std::uint8_t> rgb_row(static_cast<std::size_t>(image.width) * 3);
            while (cinfo.next_scanline < cinfo.image_height) {
                const int y = static_cast<int>(cinfo.next_scanline);
                const std::uint8_t *src = image.pixels.data() + static_cast<std::size_t>(y) * image.width * 4;
                for (int x = 0; x < image.width; ++x) {
                    const double a = static_cast<double>(src[x * 4 + 3]) / 255.0;
                    // Composite transparency against white for JPEG output
                    rgb_row[x * 3 + 0] = static_cast<std::uint8_t>(std::lround(src[x * 4 + 0] * a + 255.0 * (1.0 - a)));
                    rgb_row[x * 3 + 1] = static_cast<std::uint8_t>(std::lround(src[x * 4 + 1] * a + 255.0 * (1.0 - a)));
                    rgb_row[x * 3 + 2] = static_cast<std::uint8_t>(std::lround(src[x * 4 + 2] * a + 255.0 * (1.0 - a)));
                }
                JSAMPROW row_ptr = rgb_row.data();
                jpeg_write_scanlines(&cinfo, &row_ptr, 1);
            }

            jpeg_finish_compress(&cinfo);
            jpeg_destroy_compress(&cinfo);

            std::vector<std::uint8_t> output(mem_buf, mem_buf + mem_size);
            if (mem_buf) {
                std::free(mem_buf);
            }
            return Result<std::vector<std::uint8_t>>::success(std::move(output));
        }

        Result<std::vector<std::uint8_t>> encode_webp(const RgbaImage &image, int quality) {
            std::uint8_t *encoded = nullptr;
            const std::size_t size =
                WebPEncodeRGBA(image.pixels.data(), image.width, image.height, image.width * 4,
                               static_cast<float>(std::clamp(quality, 1, 100)), &encoded);
            if (size == 0 || !encoded) {
                if (encoded) {
                    WebPFree(encoded);
                }
                return Result<std::vector<std::uint8_t>>::failure("WEBP_ENCODE_FAILED", "WebP 编码失败");
            }
            std::vector<std::uint8_t> output(encoded, encoded + size);
            WebPFree(encoded);
            return Result<std::vector<std::uint8_t>>::success(std::move(output));
        }

    } // namespace

    ImageFormat detect_format_from_bytes(std::span<const std::uint8_t> data) {
        if (data.size() >= 8 && data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47 &&
            data[4] == 0x0D && data[5] == 0x0A && data[6] == 0x1A && data[7] == 0x0A) {
            return ImageFormat::Png;
        }
        if (data.size() >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
            return ImageFormat::Jpeg;
        }
        if (data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 &&
            std::memcmp(data.data() + 8, "WEBP", 4) == 0) {
            return ImageFormat::Webp;
        }
        if (data.size() >= 4 && ((data[0] == 'I' && data[1] == 'I' && data[2] == 42 && data[3] == 0) ||
                                 (data[0] == 'M' && data[1] == 'M' && data[2] == 0 && data[3] == 42))) {
            return ImageFormat::Tiff;
        }
        return ImageFormat::Unknown;
    }

    Result<RgbaImage> decode_image_bytes(std::span<const std::uint8_t> data) {
        const ImageFormat format = detect_format_from_bytes(data);
        switch (format) {
        case ImageFormat::Png:
            return decode_png(data);
        case ImageFormat::Jpeg:
            return decode_jpeg(data);
        case ImageFormat::Webp:
            return decode_webp(data);
        case ImageFormat::Tiff:
            return Result<RgbaImage>::failure("TIFF_MEMORY_UNSUPPORTED", "请通过文件路径打开 TIFF 图片");
        default:
            return Result<RgbaImage>::failure("UNSUPPORTED_FORMAT", "不支持的图片格式");
        }
    }

    Result<RgbaImage> decode_image_file(const std::string &path) {
        std::vector<std::uint8_t> bytes;
        std::string err;
        if (!utils::read_file_bytes(path, bytes, err)) {
            return Result<RgbaImage>::failure("FILE_READ_FAILED", err);
        }
        const ImageFormat fmt = detect_format_from_bytes(bytes);
        if (fmt == ImageFormat::Tiff ||
            (fmt == ImageFormat::Unknown && utils::detect_format_from_extension(path) == ImageFormat::Tiff)) {
            return decode_tiff_file(path);
        }
        return decode_image_bytes(bytes);
    }

    Result<std::vector<std::uint8_t>> encode_image_bytes(const RgbaImage &image, const EncodeOptions &options) {
        if (!image.valid()) {
            return Result<std::vector<std::uint8_t>>::failure("INVALID_IMAGE", "图片数据无效");
        }
        switch (options.format) {
        case ImageFormat::Png:
            return encode_png(image);
        case ImageFormat::Jpeg:
            return encode_jpeg(image, options.quality);
        case ImageFormat::Webp:
            return encode_webp(image, options.quality);
        default:
            return encode_png(image);
        }
    }

    Result<bool> encode_image_file(const RgbaImage &image, const std::string &path, const EncodeOptions &options) {
        auto encoded = encode_image_bytes(image, options);
        if (!encoded.ok || !encoded.value_opt.has_value()) {
            return Result<bool>::failure(encoded.error_code, encoded.error_message);
        }
        std::string err;
        if (!utils::write_file_bytes(path, *encoded.value_opt, err)) {
            return Result<bool>::failure("FILE_WRITE_FAILED", err);
        }
        return Result<bool>::success(true);
    }

    RgbaImage create_preview_image(const RgbaImage &source, int max_dimension) {
        if (!source.valid() || max_dimension <= 0) {
            return source;
        }
        const int max_side = std::max(source.width, source.height);
        if (max_side <= max_dimension) {
            return source;
        }

        const double scale = static_cast<double>(max_dimension) / static_cast<double>(max_side);
        const int dst_w = utils::to_pixel_size(source.width * scale);
        const int dst_h = utils::to_pixel_size(source.height * scale);

        RgbaImage dst;
        dst.width = dst_w;
        dst.height = dst_h;
        dst.source_format = source.source_format;
        dst.pixels.resize(static_cast<std::size_t>(dst_w) * static_cast<std::size_t>(dst_h) * 4);

        const double x_ratio = static_cast<double>(source.width) / static_cast<double>(dst_w);
        const double y_ratio = static_cast<double>(source.height) / static_cast<double>(dst_h);

        for (int y = 0; y < dst_h; ++y) {
            const double sy = (y + 0.5) * y_ratio - 0.5;
            const int y0 = std::clamp(static_cast<int>(std::floor(sy)), 0, source.height - 1);
            const int y1 = std::clamp(y0 + 1, 0, source.height - 1);
            const double fy = std::clamp(sy - y0, 0.0, 1.0);

            for (int x = 0; x < dst_w; ++x) {
                const double sx = (x + 0.5) * x_ratio - 0.5;
                const int x0 = std::clamp(static_cast<int>(std::floor(sx)), 0, source.width - 1);
                const int x1 = std::clamp(x0 + 1, 0, source.width - 1);
                const double fx = std::clamp(sx - x0, 0.0, 1.0);

                const std::uint8_t *p00 = source.pixels.data() + (static_cast<std::size_t>(y0) * source.width + x0) * 4;
                const std::uint8_t *p10 = source.pixels.data() + (static_cast<std::size_t>(y0) * source.width + x1) * 4;
                const std::uint8_t *p01 = source.pixels.data() + (static_cast<std::size_t>(y1) * source.width + x0) * 4;
                const std::uint8_t *p11 = source.pixels.data() + (static_cast<std::size_t>(y1) * source.width + x1) * 4;

                std::uint8_t *out = dst.pixels.data() + (static_cast<std::size_t>(y) * dst_w + x) * 4;
                for (int c = 0; c < 4; ++c) {
                    const double top = p00[c] * (1.0 - fx) + p10[c] * fx;
                    const double bot = p01[c] * (1.0 - fx) + p11[c] * fx;
                    out[c] = static_cast<std::uint8_t>(std::clamp(std::lround(top * (1.0 - fy) + bot * fy), 0L, 255L));
                }
            }
        }
        return dst;
    }

} // namespace imgarr::image
