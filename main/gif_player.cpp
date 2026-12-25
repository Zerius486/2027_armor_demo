#include "gif_player.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "AnimatedGIF.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace armor_panel {

namespace {

constexpr const char *kTag = "gif_player";

void *alloc_prefer_psram(size_t size) {
    if (size == 0) {
        return nullptr;
    }
    void *ptr = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr != nullptr) {
        return ptr;
    }
    return heap_caps_calloc(1, size, MALLOC_CAP_8BIT);
}

void free_buffer(void *ptr) {
    if (ptr != nullptr) {
        heap_caps_free(ptr);
    }
}

}  // namespace

GifPlayer::GifPlayer(Hub75Driver &driver) : driver_(driver) {}

GifPlayer::~GifPlayer() {
    close();
    if (gif_ != nullptr) {
        gif_->~AnimatedGIF();
        free_buffer(gif_);
        gif_ = nullptr;
    }
    free_buffer(panel_buf_);
    panel_buf_ = nullptr;
    panel_buf_bytes_ = 0;
}

bool GifPlayer::ensure_decoder() {
    if (gif_ == nullptr) {
        void *mem = alloc_prefer_psram(sizeof(AnimatedGIF));
        if (mem == nullptr) {
            ESP_LOGE(kTag, "Failed to allocate AnimatedGIF decoder (%u bytes)",
                     static_cast<unsigned>(sizeof(AnimatedGIF)));
            return false;
        }
        gif_ = new (mem) AnimatedGIF();
    }
    // 始终使用 GIF_DRAW_RAW + RGB888 24-bit 调色板，避免局部调色板在 8-bit COOKED 画布下花色
    gif_->begin(GIF_PALETTE_RGB888);
    return true;
}

bool GifPlayer::allocate_canvases(uint16_t w, uint16_t h) {
    free_canvases();
    if (w == 0 || h == 0) {
        return false;
    }
    const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 3U;
    canvas_ = static_cast<uint8_t *>(alloc_prefer_psram(bytes));
    prev_canvas_ = static_cast<uint8_t *>(alloc_prefer_psram(bytes));
    if (canvas_ == nullptr || prev_canvas_ == nullptr) {
        ESP_LOGE(kTag, "Failed to allocate GIF canvas (%ux%u, %u bytes x2)", w, h, static_cast<unsigned>(bytes));
        free_canvases();
        return false;
    }

    const uint16_t pw = driver_.get_width();
    const uint16_t ph = driver_.get_height();
    const size_t need_panel_bytes = static_cast<size_t>(pw) * static_cast<size_t>(ph) * 3U;
    if (panel_buf_ == nullptr || panel_buf_bytes_ < need_panel_bytes) {
        free_buffer(panel_buf_);
        panel_buf_ = static_cast<uint8_t *>(alloc_prefer_psram(need_panel_bytes));
        panel_buf_bytes_ = (panel_buf_ != nullptr) ? need_panel_bytes : 0;
        if (panel_buf_ == nullptr) {
            ESP_LOGE(kTag, "Failed to allocate panel staging buffer (%u bytes)",
                     static_cast<unsigned>(need_panel_bytes));
            free_canvases();
            return false;
        }
    }

    canvas_w_ = w;
    canvas_h_ = h;
    return true;
}

void GifPlayer::free_canvases() {
    free_buffer(canvas_);
    free_buffer(prev_canvas_);
    canvas_ = nullptr;
    prev_canvas_ = nullptr;
    canvas_w_ = 0;
    canvas_h_ = 0;
}

bool GifPlayer::load_memory(const uint8_t *data, size_t size) {
    close();
    if (data == nullptr || size == 0) {
        ESP_LOGE(kTag, "Invalid memory GIF buffer");
        return false;
    }
    if (!ensure_decoder()) {
        return false;
    }

    if (!gif_->open(const_cast<uint8_t *>(data), static_cast<int>(size), &GifPlayer::draw_callback)) {
        ESP_LOGE(kTag, "Failed to open GIF from memory (err=%d)", gif_->getLastError());
        return false;
    }

    const int w = gif_->getCanvasWidth();
    const int h = gif_->getCanvasHeight();
    if (w <= 0 || h <= 0 || w > MAX_WIDTH || h > 2048 ||
        !allocate_canvases(static_cast<uint16_t>(w), static_cast<uint16_t>(h))) {
        gif_->close();
        return false;
    }

    loaded_ = true;
    has_prev_frame_ = false;
    need_clear_on_loop_ = false;
    prev_disposal_ = 0;
    ESP_LOGI(kTag, "Loaded GIF from memory: %ux%u (%u bytes)", canvas_w_, canvas_h_, static_cast<unsigned>(size));
    return true;
}

bool GifPlayer::load_file(const char *path) {
    close();
    if (path == nullptr || path[0] == '\0') {
        ESP_LOGE(kTag, "Invalid GIF file path");
        return false;
    }
    if (!ensure_decoder()) {
        return false;
    }

    if (!gif_->open(path,
                    &GifPlayer::file_open_callback,
                    &GifPlayer::file_close_callback,
                    &GifPlayer::file_read_callback,
                    &GifPlayer::file_seek_callback,
                    &GifPlayer::draw_callback)) {
        ESP_LOGE(kTag, "Failed to open GIF file '%s' (err=%d)", path, gif_->getLastError());
        return false;
    }

    const int w = gif_->getCanvasWidth();
    const int h = gif_->getCanvasHeight();
    if (w <= 0 || h <= 0 || w > MAX_WIDTH || h > 2048 ||
        !allocate_canvases(static_cast<uint16_t>(w), static_cast<uint16_t>(h))) {
        gif_->close();
        return false;
    }

    loaded_ = true;
    has_prev_frame_ = false;
    need_clear_on_loop_ = false;
    prev_disposal_ = 0;
    ESP_LOGI(kTag, "Loaded GIF file '%s': %ux%u", path, canvas_w_, canvas_h_);
    return true;
}

void GifPlayer::close() {
    if (loaded_ && gif_ != nullptr) {
        gif_->close();
    }
    loaded_ = false;
    frame_started_ = false;
    has_prev_frame_ = false;
    need_clear_on_loop_ = false;
    prev_disposal_ = 0;
    free_canvases();
}

void GifPlayer::reset() {
    if (!loaded_ || gif_ == nullptr) {
        return;
    }
    gif_->reset();
    has_prev_frame_ = false;
    need_clear_on_loop_ = true;
    prev_disposal_ = 0;
}

void GifPlayer::clear_rect(int x, int y, int w, int h) {
    if (canvas_ == nullptr || w <= 0 || h <= 0) {
        return;
    }
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(static_cast<int>(canvas_w_), x + w);
    const int y1 = std::min(static_cast<int>(canvas_h_), y + h);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    const size_t row_bytes = static_cast<size_t>(x1 - x0) * 3U;
    for (int row = y0; row < y1; ++row) {
        uint8_t *dst = canvas_ + (static_cast<size_t>(row) * canvas_w_ + static_cast<size_t>(x0)) * 3U;
        std::memset(dst, 0, row_bytes);
    }
}

void GifPlayer::on_draw(struct gif_draw_tag *pDraw) {
    if (pDraw == nullptr || canvas_ == nullptr || pDraw->pPalette24 == nullptr || pDraw->pPixels == nullptr) {
        return;
    }

    const size_t canvas_bytes = static_cast<size_t>(canvas_w_) * static_cast<size_t>(canvas_h_) * 3U;
    if (!frame_started_) {
        if (need_clear_on_loop_) {
            std::memset(canvas_, 0, canvas_bytes);
            has_prev_frame_ = false;
            need_clear_on_loop_ = false;
        } else if (has_prev_frame_) {
            if (prev_disposal_ == 2) {
                clear_rect(prev_x_, prev_y_, prev_w_, prev_h_);
            } else if (prev_disposal_ == 3 && prev_canvas_ != nullptr) {
                std::memcpy(canvas_, prev_canvas_, canvas_bytes);
            }
        }

        if (pDraw->ucDisposalMethod == 3 && prev_canvas_ != nullptr) {
            std::memcpy(prev_canvas_, canvas_, canvas_bytes);
        }

        prev_x_ = pDraw->iX;
        prev_y_ = pDraw->iY;
        prev_w_ = pDraw->iWidth;
        prev_h_ = pDraw->iHeight;
        prev_disposal_ = pDraw->ucDisposalMethod;
        has_prev_frame_ = true;
        frame_started_ = true;
    }

    const int dst_y = pDraw->iY + pDraw->y;
    if (dst_y < 0 || dst_y >= static_cast<int>(canvas_h_)) {
        return;
    }

    const uint8_t *pal = pDraw->pPalette24;
    const uint8_t *src = pDraw->pPixels;
    const bool has_trans = (pDraw->ucHasTransparency != 0);
    const uint8_t trans_idx = pDraw->ucTransparent;

    uint8_t *row_ptr = canvas_ + static_cast<size_t>(dst_y) * canvas_w_ * 3U;
    for (int i = 0; i < pDraw->iWidth; ++i) {
        const int dst_x = pDraw->iX + i;
        if (dst_x < 0 || dst_x >= static_cast<int>(canvas_w_)) {
            continue;
        }
        const uint8_t idx = src[i];
        if (has_trans && idx == trans_idx) {
            continue;
        }
        const size_t pal_off = static_cast<size_t>(idx) * 3U;
        const size_t dst_off = static_cast<size_t>(dst_x) * 3U;
        row_ptr[dst_off + 0] = pal[pal_off + 0];
        row_ptr[dst_off + 1] = pal[pal_off + 1];
        row_ptr[dst_off + 2] = pal[pal_off + 2];
    }
}

void GifPlayer::present_canvas() {
    const uint16_t pw = driver_.get_width();
    const uint16_t ph = driver_.get_height();

    if (canvas_w_ == pw && canvas_h_ == ph) {
        driver_.draw_pixels(0, 0, pw, ph, canvas_, Hub75PixelFormat::RGB888);
        driver_.flip_buffer();
        return;
    }

    if (panel_buf_ == nullptr) {
        return;
    }

    std::memset(panel_buf_, 0, static_cast<size_t>(pw) * static_cast<size_t>(ph) * 3U);

    if (fit_mode_ == GifFitMode::kCenter) {
        const int offset_x = (static_cast<int>(pw) - static_cast<int>(canvas_w_)) / 2;
        const int offset_y = (static_cast<int>(ph) - static_cast<int>(canvas_h_)) / 2;
        for (uint16_t y = 0; y < ph; ++y) {
            const int sy = static_cast<int>(y) - offset_y;
            if (sy < 0 || sy >= static_cast<int>(canvas_h_)) {
                continue;
            }
            for (uint16_t x = 0; x < pw; ++x) {
                const int sx = static_cast<int>(x) - offset_x;
                if (sx < 0 || sx >= static_cast<int>(canvas_w_)) {
                    continue;
                }
                const size_t s_off = (static_cast<size_t>(sy) * canvas_w_ + static_cast<size_t>(sx)) * 3U;
                const size_t d_off = (static_cast<size_t>(y) * pw + static_cast<size_t>(x)) * 3U;
                panel_buf_[d_off + 0] = canvas_[s_off + 0];
                panel_buf_[d_off + 1] = canvas_[s_off + 1];
                panel_buf_[d_off + 2] = canvas_[s_off + 2];
            }
        }
    } else if (fit_mode_ == GifFitMode::kScaleFit) {
        const float scale = std::min(static_cast<float>(pw) / canvas_w_, static_cast<float>(ph) / canvas_h_);
        const int draw_w = std::max(1, static_cast<int>(canvas_w_ * scale + 0.5f));
        const int draw_h = std::max(1, static_cast<int>(canvas_h_ * scale + 0.5f));
        const int off_x = (static_cast<int>(pw) - draw_w) / 2;
        const int off_y = (static_cast<int>(ph) - draw_h) / 2;
        for (int dy = 0; dy < draw_h; ++dy) {
            const int sy = std::min(static_cast<int>(canvas_h_) - 1, (dy * static_cast<int>(canvas_h_)) / draw_h);
            const int py = off_y + dy;
            if (py < 0 || py >= static_cast<int>(ph)) {
                continue;
            }
            for (int dx = 0; dx < draw_w; ++dx) {
                const int sx = std::min(static_cast<int>(canvas_w_) - 1, (dx * static_cast<int>(canvas_w_)) / draw_w);
                const int px = off_x + dx;
                if (px < 0 || px >= static_cast<int>(pw)) {
                    continue;
                }
                const size_t s_off = (static_cast<size_t>(sy) * canvas_w_ + static_cast<size_t>(sx)) * 3U;
                const size_t d_off = (static_cast<size_t>(py) * pw + static_cast<size_t>(px)) * 3U;
                panel_buf_[d_off + 0] = canvas_[s_off + 0];
                panel_buf_[d_off + 1] = canvas_[s_off + 1];
                panel_buf_[d_off + 2] = canvas_[s_off + 2];
            }
        }
    } else {
        // kScaleFill: 等比铺满，居中裁剪
        const float scale = std::max(static_cast<float>(pw) / canvas_w_, static_cast<float>(ph) / canvas_h_);
        const int draw_w = std::max(1, static_cast<int>(canvas_w_ * scale + 0.5f));
        const int draw_h = std::max(1, static_cast<int>(canvas_h_ * scale + 0.5f));
        const int crop_x = (draw_w - static_cast<int>(pw)) / 2;
        const int crop_y = (draw_h - static_cast<int>(ph)) / 2;
        for (uint16_t y = 0; y < ph; ++y) {
            const int sy = std::clamp(((static_cast<int>(y) + crop_y) * static_cast<int>(canvas_h_)) / draw_h,
                                      0, static_cast<int>(canvas_h_) - 1);
            for (uint16_t x = 0; x < pw; ++x) {
                const int sx = std::clamp(((static_cast<int>(x) + crop_x) * static_cast<int>(canvas_w_)) / draw_w,
                                          0, static_cast<int>(canvas_w_) - 1);
                const size_t s_off = (static_cast<size_t>(sy) * canvas_w_ + static_cast<size_t>(sx)) * 3U;
                const size_t d_off = (static_cast<size_t>(y) * pw + static_cast<size_t>(x)) * 3U;
                panel_buf_[d_off + 0] = canvas_[s_off + 0];
                panel_buf_[d_off + 1] = canvas_[s_off + 1];
                panel_buf_[d_off + 2] = canvas_[s_off + 2];
            }
        }
    }

    driver_.draw_pixels(0, 0, pw, ph, panel_buf_, Hub75PixelFormat::RGB888);
    driver_.flip_buffer();
}

bool GifPlayer::step_frame(int *out_delay_ms) {
    if (!loaded_ || gif_ == nullptr) {
        return false;
    }

    frame_started_ = false;
    int delay_ms = 0;
    const int rc = gif_->playFrame(false, &delay_ms, this);
    if (rc < 0) {
        ESP_LOGE(kTag, "GIF decode error: %d", gif_->getLastError());
        return false;
    }

    if (frame_started_) {
        present_canvas();
    }

    if (rc == 0) {
        gif_->reset();
        need_clear_on_loop_ = true;
    }

    if (delay_ms <= 0) {
        delay_ms = default_frame_delay_ms_;
    }
    if (delay_ms < min_frame_delay_ms_) {
        delay_ms = min_frame_delay_ms_;
    }
    if (out_delay_ms != nullptr) {
        *out_delay_ms = delay_ms;
    }
    return true;
}

void GifPlayer::draw_callback(struct gif_draw_tag *pDraw) {
    if (pDraw == nullptr || pDraw->pUser == nullptr) {
        return;
    }
    static_cast<GifPlayer *>(pDraw->pUser)->on_draw(pDraw);
}

void *GifPlayer::file_open_callback(const char *filename, int32_t *file_size) {
    std::FILE *fp = std::fopen(filename, "rb");
    if (fp == nullptr) {
        return nullptr;
    }
    std::fseek(fp, 0, SEEK_END);
    const long size = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (file_size != nullptr) {
        *file_size = (size > 0) ? static_cast<int32_t>(size) : 0;
    }
    return fp;
}

void GifPlayer::file_close_callback(void *handle) {
    if (handle != nullptr) {
        std::fclose(static_cast<std::FILE *>(handle));
    }
}

int32_t GifPlayer::file_read_callback(struct gif_file_tag *file, uint8_t *buf, int32_t len) {
    if (file == nullptr || file->fHandle == nullptr || buf == nullptr || len <= 0) {
        return 0;
    }
    const int32_t remaining = file->iSize - file->iPos;
    if (remaining <= 0) {
        return 0;
    }
    const int32_t to_read = std::min(len, remaining);
    const size_t read_bytes = std::fread(buf, 1, static_cast<size_t>(to_read), static_cast<std::FILE *>(file->fHandle));
    file->iPos += static_cast<int32_t>(read_bytes);
    return static_cast<int32_t>(read_bytes);
}

int32_t GifPlayer::file_seek_callback(struct gif_file_tag *file, int32_t position) {
    if (file == nullptr || file->fHandle == nullptr) {
        return 0;
    }
    std::fseek(static_cast<std::FILE *>(file->fHandle), position, SEEK_SET);
    const long actual = std::ftell(static_cast<std::FILE *>(file->fHandle));
    file->iPos = (actual >= 0) ? static_cast<int32_t>(actual) : 0;
    return file->iPos;
}

void run_gif_demo_loop(Hub75Driver &driver, const uint8_t *gif_data, size_t gif_size) {
    static GifPlayer player(driver);
    player.set_fit_mode(GifFitMode::kScaleFit);

    if (!player.load_memory(gif_data, gif_size)) {
        ESP_LOGE(kTag, "Failed to load embedded animation (%u bytes)", static_cast<unsigned>(gif_size));
        return;
    }

    ESP_LOGI(kTag,
             "Playing embedded animation (%ux%u, %u bytes)",
             player.canvas_width(),
             player.canvas_height(),
             static_cast<unsigned>(gif_size));

    uint32_t frame_count = 0;
    while (true) {
        const int64_t t_start_us = esp_timer_get_time();
        int delay_ms = 50;
        if (!player.step_frame(&delay_ms)) {
            ESP_LOGW(kTag, "Frame decode failed, resetting GIF stream");
            player.reset();
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        ++frame_count;
        if (frame_count == 1 || frame_count == 24) {
            const int64_t render_us = esp_timer_get_time() - t_start_us;
            ESP_LOGI(kTag, "Frame #%lu rendered in %lld us (delay=%d ms)",
                     static_cast<unsigned long>(frame_count),
                     static_cast<long long>(render_us),
                     delay_ms);
        }

        const int64_t elapsed_ms = (esp_timer_get_time() - t_start_us) / 1000LL;
        const int64_t wait_ms = static_cast<int64_t>(delay_ms) - elapsed_ms;
        if (wait_ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>(wait_ms)));
        } else {
            vTaskDelay(1);
        }
    }
}

}  // namespace armor_panel
