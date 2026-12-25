# 2027_armor_demo

**RoboMaster 2027 赛季装甲板预览**（RM 2027 Armor Plate Preview）——基于原生 **ESP-IDF v5.5.7（C++）** 的 **ESP32-S3（HY-ESP32-S3 N16R8）+ SeenGreat RGB Matrix P3.0 64×64（HUB75E，1/32 扫）** 静态装甲板数字显示工程。

- **底层显示驱动**：托管组件 `esphome/esp-hub75`（`^0.4.0`），基于 ESP32-S3 `LCD_CAM + GDMA` 实现零 CPU 占用的双缓冲持续刷新与 8-bit CIE1931 GAMMA 校正
- **渲染与配置**：无依赖 24-bit 静态 BMP 渲染器（`main/bmp_renderer.cpp`），通过编译参数 **`ARMOR_COLOR`**（`blue` | `red`）与 **`ARMOR_NUMBER`**（`1`~`7`）选择显示内容，默认为 **`blue` + `1`**，编译时仅嵌入当前选中的单张 `64×64` BMP 图片

## 硬件接线（`HY-ESP32-S3` 左排针 `J1` ↔ 屏背面 `HUB75E IN`）

引脚全部位于开发板左排针 `J1`，避开 OPI PSRAM（`IO35/36/37`）、Strapping（`IO0/3/45/46`）、CH343P UART（`IO43/44`）、原生 USB/JTAG（`IO19/20`）及板载 WS2812（`IO48`）；右排针 `J2` 全部留空。

| HUB75E `IN` 针脚 | 信号 | `HY-ESP32-S3` (`J1`) | 说明 |
| :---: | :---: | :---: | :--- |
| 1 / 2 / 3 | `R1` / `G1` / `B1` | `GPIO4` / `GPIO5` / `GPIO6` | 上半屏 RGB 数据 |
| 5 / 6 / 7 | `R2` / `G2` / `B2` | `GPIO7` / `GPIO15` / `GPIO16` | 下半屏 RGB 数据 |
| 9 / 10 / 11 / 12 | `A` / `B` / `C` / `D` | `GPIO17` / `GPIO18` / `GPIO8` / `GPIO9` | 行地址线（`J1` 跳过 `GPIO3`、`GPIO46`） |
| 8 | **`E`** | **`GPIO10`** | 1/32 扫必接（位于 `B2` 旁） |
| 13 / 14 / 15 | `CLK` / `LAT` / `OE` | `GPIO11` / `GPIO12` / `GPIO13` | 时钟 / 锁存 / 输出使能 |
| 4 / 16 | `GND` | `GND`（`J1-22`） | 与屏内 `VH4` 黑线直通，必须共地 |

### 供电要求

- 点阵屏需接入独立 **5V / 4A~5A** 直流电源至背面 `VH4` 座（通电前务必核对 PCB `+5V` / `GND` 丝印）。
- 调试时 ESP32-S3 走电脑 Type-C 供电，两者必须共地；**严禁**从 ESP32-S3 的 `5V` 排针靠电脑 USB 给屏供电，或长时间仅插信号线导致 IO 寄生供电。
- 脱离电脑独立运行时，请使用 5V / 5A+ 同步降压 DC-DC 从输出端星型分两路分别供电。

## 目录结构

```text
2027_armor_demo/
├── assets/digits/               # 红/蓝 1~7 静态 64x64 24-bit BMP 图片（共 14 张）
├── main/
│   ├── CMakeLists.txt           # 按 ARMOR_COLOR / ARMOR_NUMBER 仅嵌入单张静态 BMP
│   ├── Kconfig.projbuild        # menuconfig 选项（颜色与数字）
│   ├── idf_component.yml        # 依赖 esphome/esp-hub75 (^0.4.0)
│   ├── panel_config.hpp         # 引脚映射、时钟频率、亮度与批次适配开关
│   ├── bmp_renderer.hpp / .cpp  # 无依赖 24-bit BMP 静态渲染器
│   └── main.cpp                 # 初始化 HUB75 DMA 并渲染选定静态数字
├── partitions.csv               # 16MB 分区表：4MB factory + 8MB storage
├── sdkconfig.defaults           # ESP32-S3 / 240MHz / 16MB QIO / 8MB 80MHz OPI PSRAM
├── .clangd                      # 适配 esp-clang clangd 静态分析
└── CMakeLists.txt
```

## 构建与烧录

```powershell
# 使用 VS Code ESP32 Profile 打开工程
code --profile "ESP32" d:\Projects\2027_armor_demo

# 默认构建：蓝色 1（仅嵌入 blue_1.bmp）
idf-shell idf.py build

# 指定颜色（blue | red）与数字（1~7）
idf-shell idf.py -DARMOR_COLOR=red -DARMOR_NUMBER=3 build
idf-shell idf.py -DARMOR_COLOR=blue -DARMOR_NUMBER=7 build

# 清空 CLI 覆盖项，恢复默认（blue 1）
idf-shell idf.py -DARMOR_COLOR= -DARMOR_NUMBER= build

# 烧录与串口监视（按实际 COM 号替换）
idf-shell idf.py -p COM4 flash monitor
```

也可以通过 `idf-shell idf.py menuconfig` → **`Armor Demo Configuration`** 图形化选择颜色与数字（CLI `-D` 参数优先级高于 Kconfig）。

## 更换图片与硬件调参

- **更换数字图片**：直接替换 `assets/digits/{blue,red}_{1..7}.bmp`（`64×64` 无压缩 24-bit BMP，黑底高对比度效果最佳）后重新编译烧录。
- **硬件适配开关**（均位于 `main/panel_config.hpp`）：
  - 上电全黑不亮：将 `kShiftDriver` 改为 `Hub75ShiftDriver::FM6126A`
  - 绿蓝通道互换：将 `kPanelSwapGB` 改为 `true`（兼容 RBG 批次面板）
  - 杜邦线过长花屏：将 `kClockSpeed` 降至 `Hub75ClockSpeed::HZ_8M`
  - 起步亮度调整：修改 `kInitialBrightness`（范围 `0~255`，默认 `64` 约 25%）
