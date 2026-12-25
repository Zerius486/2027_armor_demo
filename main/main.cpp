#include <cstddef>
#include <cstdint>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hub75.h"
#include "panel_config.hpp"

#if !ARMOR_BUILD_EASTER_EGG
#include "bmp_renderer.hpp"

extern const uint8_t armor_bmp_start[] asm(ARMOR_BMP_SYM_START);
extern const uint8_t armor_bmp_end[] asm(ARMOR_BMP_SYM_END);
#else
#include "gif_player.hpp"

extern const uint8_t easter_egg_start[] asm("_binary_easter_egg_bin_start");
extern const uint8_t easter_egg_end[] asm("_binary_easter_egg_bin_end");
#endif

namespace {

constexpr const char *kTag = "armor_demo";

}  // namespace

extern "C" void app_main(void) {
    const Hub75Config config = armor_panel::make_panel_config();
    ESP_LOGI(kTag,
             "Initializing SeenGreat P3.0 %ux%u HUB75E (brightness=%u, swap_gb=%d, clk=%lu Hz)",
             config.panel_width,
             config.panel_height,
             config.brightness,
             armor_panel::kPanelSwapGB ? 1 : 0,
             static_cast<unsigned long>(config.output_clock_speed));
    ESP_LOGI(kTag,
             "Pins J1 -> R1:%d G1:%d B1:%d R2:%d G2:%d B2:%d | A:%d B:%d C:%d D:%d E:%d | CLK:%d LAT:%d OE:%d",
             config.pins.r1,
             config.pins.g1,
             config.pins.b1,
             config.pins.r2,
             config.pins.g2,
             config.pins.b2,
             config.pins.a,
             config.pins.b,
             config.pins.c,
             config.pins.d,
             config.pins.e,
             config.pins.clk,
             config.pins.lat,
             config.pins.oe);

    static Hub75Driver driver(config);
    if (!driver.begin()) {
        ESP_LOGE(kTag, "Failed to initialize HUB75 driver");
        return;
    }

    ESP_LOGI(kTag, "HUB75 DMA refresh running (%ux%u)", driver.get_width(), driver.get_height());

#if !ARMOR_BUILD_EASTER_EGG
    const size_t bmp_size = static_cast<size_t>(armor_bmp_end - armor_bmp_start);
    if (!armor_panel::render_bmp_to_hub75(driver, armor_bmp_start, bmp_size)) {
        ESP_LOGE(kTag, "Failed to render static digit %s %d (%u bytes)",
                 ARMOR_BUILD_COLOR_STR,
                 ARMOR_BUILD_NUMBER,
                 static_cast<unsigned>(bmp_size));
        return;
    }

    ESP_LOGI(kTag,
             "Displayed static armor digit: %s %d (%u bytes)",
             ARMOR_BUILD_COLOR_STR,
             ARMOR_BUILD_NUMBER,
             static_cast<unsigned>(bmp_size));

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
#else
    const size_t anim_size = static_cast<size_t>(easter_egg_end - easter_egg_start);
    armor_panel::run_gif_demo_loop(driver, easter_egg_start, anim_size);
#endif
}
