#pragma once

#include <cstddef>
#include <cstdint>

#include "hub75.h"

class AnimatedGIF;
struct gif_draw_tag;
struct gif_file_tag;

namespace armor_panel {

enum class GifFitMode {
    kCenter,     // 居中裁剪（不缩放）
    kScaleFit,   // 等比缩放完整显示（黑边留空，默认）
    kScaleFill,  // 等比缩放铺满（裁剪超出部分）
};

class GifPlayer {
public:
    explicit GifPlayer(Hub75Driver &driver);
    ~GifPlayer();

    GifPlayer(const GifPlayer &) = delete;
    GifPlayer &operator=(const GifPlayer &) = delete;

    // 从 Flash/RAM 内存加载 GIF（支持 EMBED_FILES）
    bool load_memory(const uint8_t *data, size_t size);

    // 从文件系统路径加载 GIF（如 SPIFFS / LittleFS / SD 卡）
    bool load_file(const char *path);

    void close();
    void reset();

    void set_fit_mode(GifFitMode mode) { fit_mode_ = mode; }
    void set_default_frame_delay_ms(int default_ms) { default_frame_delay_ms_ = default_ms; }
    void set_min_frame_delay_ms(int min_ms) { min_frame_delay_ms_ = min_ms; }

    // 解码并输出下一帧到 HUB75 双缓冲；播完最后一帧自动无残影循环回第 0 帧
    bool step_frame(int *out_delay_ms = nullptr);

    bool is_loaded() const { return loaded_; }
    uint16_t canvas_width() const { return canvas_w_; }
    uint16_t canvas_height() const { return canvas_h_; }

private:
    bool ensure_decoder();
    bool allocate_canvases(uint16_t w, uint16_t h);
    void free_canvases();
    void clear_rect(int x, int y, int w, int h);
    void on_draw(struct gif_draw_tag *pDraw);
    void present_canvas();

    static void draw_callback(struct gif_draw_tag *pDraw);
    static void *file_open_callback(const char *filename, int32_t *file_size);
    static void file_close_callback(void *handle);
    static int32_t file_read_callback(struct gif_file_tag *file, uint8_t *buf, int32_t len);
    static int32_t file_seek_callback(struct gif_file_tag *file, int32_t position);

    Hub75Driver &driver_;
    AnimatedGIF *gif_ = nullptr;

    uint8_t *canvas_ = nullptr;
    uint8_t *prev_canvas_ = nullptr;
    uint8_t *panel_buf_ = nullptr;
    size_t panel_buf_bytes_ = 0;

    uint16_t canvas_w_ = 0;
    uint16_t canvas_h_ = 0;
    bool loaded_ = false;

    GifFitMode fit_mode_ = GifFitMode::kScaleFit;
    int default_frame_delay_ms_ = 50;
    int min_frame_delay_ms_ = 20;

    bool frame_started_ = false;
    bool has_prev_frame_ = false;
    bool need_clear_on_loop_ = false;
    uint8_t prev_disposal_ = 0;
    int prev_x_ = 0;
    int prev_y_ = 0;
    int prev_w_ = 0;
    int prev_h_ = 0;
};

// 特殊构建模式的动画循环入口
void run_gif_demo_loop(Hub75Driver &driver, const uint8_t *gif_data, size_t gif_size);

}  // namespace armor_panel
