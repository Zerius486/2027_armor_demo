#include "bmp_renderer.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"

namespace armor_panel {

namespace {

constexpr const char *kTag = "bmp_renderer";

uint16_t read_u16_le(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t read_u32_le(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

int32_t read_i32_le(const uint8_t *p) {
    return static_cast<int32_t>(read_u32_le(p));
}

}  // namespace

bool render_bmp_to_hub75(Hub75Driver &driver, const uint8_t *bmp_data, size_t bmp_size) {
    if (bmp_data == nullptr || bmp_size < 54U) {
        ESP_LOGE(kTag, "Invalid BMP buffer (size=%u)", static_cast<unsigned>(bmp_size));
        return false;
    }

    if (bmp_data[0] != 'B' || bmp_data[1] != 'M') {
        ESP_LOGE(kTag, "Invalid BMP signature");
        return false;
    }

    const uint32_t pixel_offset = read_u32_le(bmp_data + 10);
    const uint32_t dib_size = read_u32_le(bmp_data + 14);
    if (dib_size < 40U || pixel_offset >= bmp_size) {
        ESP_LOGE(kTag, "Unsupported BMP header (dib=%lu, offset=%lu, size=%u)",
                 static_cast<unsigned long>(dib_size),
                 static_cast<unsigned long>(pixel_offset),
                 static_cast<unsigned>(bmp_size));
        return false;
    }

    const int32_t raw_w = read_i32_le(bmp_data + 18);
    const int32_t raw_h = read_i32_le(bmp_data + 22);
    const uint16_t bpp = read_u16_le(bmp_data + 28);
    const uint32_t compression = read_u32_le(bmp_data + 30);

    if (raw_w <= 0 || raw_h == 0 || bpp != 24U || compression != 0U) {
        ESP_LOGE(kTag, "Unsupported BMP format (w=%ld, h=%ld, bpp=%u, comp=%lu)",
                 static_cast<long>(raw_w),
                 static_cast<long>(raw_h),
                 bpp,
                 static_cast<unsigned long>(compression));
        return false;
    }

    const int32_t img_w = raw_w;
    const bool top_down = (raw_h < 0);
    const int32_t img_h = top_down ? -raw_h : raw_h;
    const size_t src_stride = (static_cast<size_t>(img_w) * 3U + 3U) & ~static_cast<size_t>(3U);
    if (static_cast<size_t>(pixel_offset) + src_stride * static_cast<size_t>(img_h) > bmp_size) {
        ESP_LOGE(kTag, "BMP pixel data truncated");
        return false;
    }

    const uint16_t pw = driver.get_width();
    const uint16_t ph = driver.get_height();
    const size_t rgb_bytes = static_cast<size_t>(pw) * static_cast<size_t>(ph) * 3U;
    uint8_t *rgb_buf = static_cast<uint8_t *>(heap_caps_calloc(1, rgb_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (rgb_buf == nullptr) {
        rgb_buf = static_cast<uint8_t *>(heap_caps_calloc(1, rgb_bytes, MALLOC_CAP_8BIT));
    }
    if (rgb_buf == nullptr) {
        ESP_LOGE(kTag, "Failed to allocate RGB staging buffer (%u bytes)", static_cast<unsigned>(rgb_bytes));
        return false;
    }

    const uint8_t *pixels = bmp_data + pixel_offset;
    const int32_t off_x = (static_cast<int32_t>(pw) - img_w) / 2;
    const int32_t off_y = (static_cast<int32_t>(ph) - img_h) / 2;

    const int32_t dst_y_start = std::max<int32_t>(0, off_y);
    const int32_t dst_y_end = std::min<int32_t>(ph, off_y + img_h);
    const int32_t dst_x_start = std::max<int32_t>(0, off_x);
    const int32_t dst_x_end = std::min<int32_t>(pw, off_x + img_w);

    for (int32_t dy = dst_y_start; dy < dst_y_end; ++dy) {
        const int32_t sy = dy - off_y;
        const int32_t file_row = top_down ? sy : (img_h - 1 - sy);
        const uint8_t *src_row = pixels + static_cast<size_t>(file_row) * src_stride;
        uint8_t *dst_row = rgb_buf + static_cast<size_t>(dy) * pw * 3U;

        for (int32_t dx = dst_x_start; dx < dst_x_end; ++dx) {
            const int32_t sx = dx - off_x;
            const size_t s_off = static_cast<size_t>(sx) * 3U;
            const size_t d_off = static_cast<size_t>(dx) * 3U;
            // BMP 像素通道顺序为 BGR，转换为 HUB75 RGB888
            dst_row[d_off + 0] = src_row[s_off + 2];
            dst_row[d_off + 1] = src_row[s_off + 1];
            dst_row[d_off + 2] = src_row[s_off + 0];
        }
    }

    driver.draw_pixels(0, 0, pw, ph, rgb_buf, Hub75PixelFormat::RGB888);
    driver.flip_buffer();
    heap_caps_free(rgb_buf);
    return true;
}

}  // namespace armor_panel
