#pragma once

#include <cstdint>

#include "hub75.h"

namespace armor_panel {

// SeenGreat RGB Matrix P3.0 64x64 (HUB75E, 1/32 scan)
constexpr uint16_t kPanelWidth = 64;
constexpr uint16_t kPanelHeight = 64;

// 部分 SeenGreat P3.0 64x64 批次为 RBG 像素序；若绿/蓝互换，设为 true 即可（无需改接线）
constexpr bool kPanelSwapGB = false;

// 若上电全黑不亮，可切换为 Hub75ShiftDriver::FM6126A（兼容 ICN2038S）
constexpr Hub75ShiftDriver kShiftDriver = Hub75ShiftDriver::GENERIC;

// 杜邦线直连保守起步频率；稳定后可升至 HZ_16M / HZ_20M，花屏则降至 HZ_8M
constexpr Hub75ClockSpeed kClockSpeed = Hub75ClockSpeed::HZ_10M;

// 起步亮度（0-255），64 约 25%，避免刺眼或瞬时过流
constexpr uint8_t kInitialBrightness = 64;

// HY-ESP32-S3 N16R8 左排针 (J1) 映射，避开 OPI PSRAM(35/36/37)、Strapping(0/3/45/46)、
// UART(43/44)、原生 USB(19/20) 与板载 WS2812(48)；右侧 J2 整排留空
namespace pins {
constexpr int8_t kR1 = 4;
constexpr int8_t kG1 = 5;
constexpr int8_t kB1 = 6;
constexpr int8_t kR2 = 7;
constexpr int8_t kG2 = 15;
constexpr int8_t kB2 = 16;

constexpr int8_t kA = 17;
constexpr int8_t kB = 18;
constexpr int8_t kC = 8;
constexpr int8_t kD = 9;
constexpr int8_t kE = 10;

constexpr int8_t kClk = 11;
constexpr int8_t kLat = 12;
constexpr int8_t kOe = 13;
}  // namespace pins

inline Hub75Config make_panel_config() {
    Hub75Config config{};
    config.panel_width = kPanelWidth;
    config.panel_height = kPanelHeight;
    config.scan_wiring = Hub75ScanWiring::STANDARD_TWO_SCAN;
    config.shift_driver = kShiftDriver;

    config.pins.r1 = pins::kR1;
    config.pins.g1 = kPanelSwapGB ? pins::kB1 : pins::kG1;
    config.pins.b1 = kPanelSwapGB ? pins::kG1 : pins::kB1;

    config.pins.r2 = pins::kR2;
    config.pins.g2 = kPanelSwapGB ? pins::kB2 : pins::kG2;
    config.pins.b2 = kPanelSwapGB ? pins::kG2 : pins::kB2;

    config.pins.a = pins::kA;
    config.pins.b = pins::kB;
    config.pins.c = pins::kC;
    config.pins.d = pins::kD;
    config.pins.e = pins::kE;

    config.pins.clk = pins::kClk;
    config.pins.lat = pins::kLat;
    config.pins.oe = pins::kOe;

    config.output_clock_speed = kClockSpeed;
    config.min_refresh_rate = 60;
    config.latch_blanking = 1;
    config.double_buffer = true;
    config.brightness = kInitialBrightness;
    return config;
}

}  // namespace armor_panel
