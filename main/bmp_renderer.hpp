#pragma once

#include <cstddef>
#include <cstdint>

#include "hub75.h"

namespace armor_panel {

// 解析无压缩 24-bit BMP（支持自底向上与自顶向下）并居中输出至 HUB75 双缓冲后翻转显示
bool render_bmp_to_hub75(Hub75Driver &driver, const uint8_t *bmp_data, size_t bmp_size);

}  // namespace armor_panel
