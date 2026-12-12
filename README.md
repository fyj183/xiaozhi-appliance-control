# 基于小智 AI 的智能家居控制课程设计

基于 ESP32-S3 的语音智能家居控制系统，在开源项目 xiaozhi-esp32 基础上二次开发，实现自定义唤醒词与四路家电的语音、网页双通道控制。

A voice-controlled smart home terminal on ESP32-S3, forked from xiaozhi-esp32 with a custom offline wake word and dual-channel appliance control.

---

## 项目简介

本项目把一块只能对话的语音助手，扩展成可以真正控制家电的终端。

语音唤醒与唤醒词识别在本地完成，对话和语音指令经小智官方服务；网页控制走公共 MQTT broker；本地第二块屏幕实时显示各路通断状态。三条通道彼此独立，网页通道断开不影响语音，反过来也一样。

主要工作集中在三处：把唤醒词换成本地识别的自定义词「小轲同学」，在固件中接入四路继电器与状态指示，并为第二块 OLED 单独开一条 I²C 总线做状态显示。

![运行效果](https://aka.doubaocdn.com/s/HbylKUb0wH)

*上电运行：1.3 寸屏四格显示四路通断状态，左侧为四路继电器模块，右侧为扬声器*

## 功能特性

- **自定义唤醒词**：本地识别的「小轲同学」，基于 MultiNet7 中文模型，断网也能唤醒
- **四路家电控制**：电视、空调、台灯、风扇，继电器动作与状态指示灯同步，界面、云端、实物三者状态一致
- **双通道控制**：语音（MCP 工具）与网页（MQTT）互不依赖，任一通道失效不影响另一条
- **双屏分工**：0.96 寸屏负责对话表情与状态图标，1.3 寸屏专职显示四路家电通断
- **自带中文字库**：14px 中文点阵字库随固件编译，解决上游子集字库缺字导致的显示不全
- **完整硬件文档**：附接线说明书，覆盖引脚分配、模块接线、负载接法与供电估算

## 硬件清单

| 序号 | 模块 | 型号或规格 | 数量 | 供电 |
|:---:|---|:---:|:---:|:---:|
| 1 | 主控板 | ESP32-S3-N16R8（16MB Flash / 8MB PSRAM） | 1 | USB 5V |
| 2 | 麦克风 | INMP441（I2S 数字 MEMS） | 1 | 3.3V |
| 3 | 功放 | MAX98357A（I2S 数字功放） | 1 | 5V |
| 4 | 扬声器 | 4Ω 3W 带腔体全频 | 1 | — |
| 5 | 主显示屏 | SSD1306　0.96 英寸　128×64 | 1 | 3.3V |
| 6 | 状态显示屏 | SH1106　1.3 英寸　128×64 | 1 | 3.3V |
| 7 | 继电器 | 四路 5V 光耦隔离 | 1 | 5V |
| 8 | 指示灯 | 发光二极管 + 1kΩ 限流电阻 | 4 | 3.3V |
| 9 | 被控灯具 | LED 灯，调试阶段代替家电 | 4 | 依灯具 |

## 引脚分配

板型为 `bread-compact-wifi`，板载已占用麦克风（GPIO4/5/6）、功放（GPIO7/15/16）、两块屏之外的按键与 USB 等。下表为本项目新增的引脚。

| GPIO | 连接对象 | 有效电平 | 说明 |
|:---:|---|:---:|---|
| 1 | 电视继电器 IN1 | 低电平吸合 | — |
| 2 | 空调继电器 IN2 | 低电平吸合 | — |
| 3 | 台灯继电器 IN3 | 低电平吸合 | strapping 引脚，复位瞬间需留意 |
| 17 | 风扇继电器 IN4 | 低电平吸合 | 原定 GPIO18，因冲突改至 17 |
| 10 | 电视指示灯 | 高电平点亮 | 串联 1kΩ |
| 11 | 空调指示灯 | 高电平点亮 | 串联 1kΩ |
| 21 | 台灯指示灯 | 高电平点亮 | 串联 1kΩ |
| 38 | 风扇指示灯 | 高电平点亮 | 串联 1kΩ |
| 12 | 状态屏 SDA | — | I2C_NUM_1 |
| 13 | 状态屏 SCL | — | I2C_NUM_1，400kHz |

主显示屏沿用板载 I²C：SDA 为 GPIO41，SCL 为 GPIO42。GPIO8、9、14、18 保持空闲。

完整的模块接线、继电器负载侧接法与供电估算见 [硬件接线说明](docs/硬件接线说明.md)。

> **GPIO19 与 GPIO20 严禁占用**。这两脚是原生 USB 数据线，接上任何外设后烧录串口会立即消失，设备管理器中表现为 COM 口不见，且无法再通过 USB 恢复。

## 代码结构

在原有工程基础上新增的文件位于 `main/boards/bread-compact-wifi/`：

| 文件 | 作用 |
|---|---|
| `appliance_controller.h` / `.cc` | 四路继电器与指示灯控制，同时写入两者；注册 MCP 工具 |
| `web_mqtt.h` / `.cc` | 公网 MQTT 上下行，提供网页控制通道 |
| `appliance_lcd.h` / `.cc` | 第二块 1.3 寸屏（SH1106），独立 I²C 总线与 LVGL 显示设备 |
| `font_cjk_14_1.c` | 14px 中文点阵字库，lv_font_conv 生成 |
| `appliance_panel.h` / `.cc` | 早期单屏方案，已被双屏取代，保留备查 |
| `compact_wifi_board.cc` | 板级装配，负责初始化上述模块 |

对外暴露两个 MCP 工具：`self.appliance.set_power` 按通道号开关单路，`self.appliance.get_status` 返回四路当前状态。两者供语音指令调用。

## 编译与烧录

环境：ESP-IDF v6.1.1，VS Code + ESP-IDF 插件。

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COM3 flash monitor
```

首次编译或新增了源文件时，先执行一次配置：

```bash
idf.py reconfigure
```

### 必须用 idf.py build

不要使用仓库自带的 `python scripts/build.py`。该脚本会依据 Kconfig 强制把 `CONFIG_USE_CUSTOM_WAKE_WORD` 写回 `n`，自定义唤醒词会直接失效。

### 自定义唤醒词配置

`menuconfig` 中的唤醒词选项为 choice 类型，选中后保存不生效。需要直接修改 `sdkconfig` 或写入 `sdkconfig.defaults`：

```
CONFIG_USE_CUSTOM_WAKE_WORD=y
CONFIG_CUSTOM_WAKE_WORD="xiao ke tong xue"
CONFIG_CUSTOM_WAKE_WORD_DISPLAY="小轲同学"
CONFIG_CUSTOM_WAKE_WORD_THRESHOLD=20
CONFIG_SR_MN_CN_MULTINET7_QUANT=y
CONFIG_USE_AFE_WAKE_WORD=n
```

MultiNet7 中文模型约 2.26MB，加上基础资源后 `generated_assets.bin` 约 2.95MB，assets 分区为 8MB，余量充足。

### 已知编译问题

`esp_video` 组件的 Kconfig 引用了不存在的 `data_reprocessing` 选项，首次编译会报错。打开：

```
managed_components/espressif__esp_video/Kconfig
```

找到引用该选项的 `rsource` 行，注释掉即可。该项目不使用摄像头，不影响功能。

## 使用方式

**语音**：说出唤醒词「小轲同学」，听到提示音后说「打开电视」「关闭风扇」，四路分别对应电视、空调、台灯、风扇。

**网页**：打开配套 HTML 页面，连接 MQTT broker 后点击四个按钮。页面订阅 state 主题获取设备真实状态，而非本地推断。

**屏幕**：1.3 寸屏以四格形式实时显示各路通断，与继电器动作同步，网页和语音操作都会即时反映。

### MQTT 配置

地址与主题在 `web_mqtt.cc` 中定义，默认使用公共 broker：

```
BROKER    mqtt://broker.emqx.io:1883
CMD 主题  <前缀>/cmd      载荷形如 lamp:1
STATE 主题 <前缀>/state    载荷为四路状态的 JSON，qos1、retain
```

> 公共 broker 上任何人猜到主题即可控制你的设备。**请把主题前缀改成自己的随机串**，或换用私有 broker。仓库中的前缀已置为占位符。

## 踩坑记录

开发和调试过程中遇到并已解决的问题，记录下来供复现时参考。

- **唤醒词模型加载失败**：`MODEL_LOADER: Can not find model` 与 `AfeWakeWord: wakenet model not found` 同时出现，根因是 `CONFIG_USE_AFE_WAKE_WORD` 与对应的 `CONFIG_SR_WN_*` 未同时开启，导致资源没被打包进 assets。
- **menuconfig 存不住唤醒词选项**：改为直接编辑 `sdkconfig`，见上文。
- **新增源文件不参与编译**：板级源文件由通配符收集，新增文件后未执行 `idf.py reconfigure`，构建系统不会感知。
- **LVGL 调用触发 task_wdt**：构造阶段无锁操作 LVGL 会导致看门狗复位，所有 UI 操作须走 `DisplayLockGuard`。
- **1.3 寸屏全白雪花**：该屏为 SH1106 而非 SSD1306，两者引脚和地址相同但显存组织不同，必须使用 SH1106 专用驱动。
- **中文显示缺字**：表现形式是「电视」显示成「电」、「关」单独占一行，容易被误判为宽度或坐标问题。根因是上游字库为子集化字体，缺少所需字形，需自行生成字库。
- **GPIO19/20 驱动 LED 导致串口消失**：见上文的引脚警告。
- **MQTT 周期性掉线**：表现为 `No PING_RESP` 后断开重连，源于 WiFi 省电模式，可通过 `esp_wifi_set_ps(WIFI_PS_NONE)` 与增大 keepalive 缓解。

## 来源与许可

本项目基于 [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) 修改，原作者版权声明为 Copyright (c) 2025 Shenzhen Xinzhi Future Technology Co., Ltd. 及 Project Contributors，遵循 MIT 协议发布，许可全文见仓库根目录 `LICENSE`。

本仓库的修改部分（四路家电控制、网页 MQTT 控制通道、双屏显示与中文字库适配、硬件接线文档）同样以 MIT 协议发布。

本项目为非官方第三方修改版，与原作者及其公司无隶属或合作关系，未获其背书。「小智」等相关名称与标识的权利归其各自所有者。

本项目仅供个人学习与技术研究使用。

## 致谢

- [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)：提供完整的语音交互固件框架与板级抽象
- [xiaozhi-fonts](https://github.com/78/xiaozhi-fonts)：字体资源组织方式
- [LVGL](https://lvgl.io/)：图形界面库
- [Espressif ESP-IDF](https://github.com/espressif/esp-idf)：开发框架与 `esp_lcd`、`esp-sr` 等组件