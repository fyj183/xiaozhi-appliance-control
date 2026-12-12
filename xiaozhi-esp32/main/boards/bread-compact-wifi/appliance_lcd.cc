#include <esp_lcd_panel_sh1106.h>
#include "appliance_lcd.h"

#include <lvgl.h>
#include <esp_log.h>
#include <cstdio>
#include <cstring>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_lvgl_port.h>

LV_FONT_DECLARE(font_cjk_14_1);

LV_FONT_DECLARE(BUILTIN_TEXT_FONT);

static const char* TAG = "ApplianceLcd";

#define LCD_SDA_PIN GPIO_NUM_12
#define LCD_SCL_PIN GPIO_NUM_13

namespace {

constexpr int kCount = 4;
const char* kNames[kCount] = {"电视", "空调", "台灯", "风扇"};

ApplianceController* s_appliance = nullptr;
i2c_master_bus_handle_t s_bus = nullptr;
lv_display_t* s_disp = nullptr;
lv_obj_t* s_labels[kCount] = {};
bool s_ui_ready = false;

void CreateUi() {
    lv_obj_t* scr = lv_display_get_screen_active(s_disp);   // ← ① 这行必须补回来

    // 这块屏是 1bit 反色：white 才是"灭"
    lv_obj_set_style_bg_color(scr, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    for (int i = 0; i < kCount; ++i) {
        lv_obj_t* label = lv_label_create(scr);
        lv_obj_set_size(label, 60, 26);
        lv_obj_set_pos(label, 2 + (i % 2) * 64, 4 + (i / 2) * 30);

        lv_obj_set_style_text_font(label, &font_cjk_14_1, 0);   // ← ② 原来是 BUILTIN_TEXT_FONT
        lv_obj_set_style_text_color(label, lv_color_black(), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_style_pad_all(label, 0, 0);

        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
        lv_label_set_text(label, "");
        s_labels[i] = label;
    }
    ESP_LOGI(TAG, "ui created");
}



void TimerCallback(lv_timer_t*) {
    if (s_disp == nullptr) return;

    if (!s_ui_ready) {
        CreateUi();
        s_ui_ready = true;
    }
    if (s_appliance == nullptr) return;

    for (int i = 0; i < kCount; ++i) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%s:%s", kNames[i], s_appliance->GetPower(i) ? "开" : "关");
        if (strcmp(lv_label_get_text(s_labels[i]), buf) != 0) {
            lv_label_set_text(s_labels[i], buf);
        }
    }
}

}  // namespace

void ApplianceLcd::Init(ApplianceController* appliance) {
    s_appliance = appliance;

    // 1) 独立的 I2C 总线（I2C_NUM_1，GPIO8/9）
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_1;
    bus_cfg.sda_io_num = LCD_SDA_PIN;
    bus_cfg.scl_io_num = LCD_SCL_PIN;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.intr_priority = 0;
    bus_cfg.trans_queue_depth = 0;
    bus_cfg.flags.enable_internal_pullup = 1;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &s_bus));

    // 2) 面板 IO
    esp_lcd_panel_io_i2c_config_t io_cfg = {};
    io_cfg.dev_addr = 0x3C;
    io_cfg.scl_speed_hz = 400 * 1000;
    io_cfg.control_phase_bytes = 1;
    io_cfg.dc_bit_offset = 6;
    io_cfg.lcd_cmd_bits = 8;
    io_cfg.lcd_param_bits = 8;
    io_cfg.flags.dc_low_on_data = 0;
    io_cfg.flags.disable_control_phase = 0;

    esp_lcd_panel_io_handle_t io = nullptr;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(s_bus, &io_cfg, &io));

    // 3) 面板（先用 SSD1306 驱动；若是 SH1106 会整体右移 2px，后面再切）
    esp_lcd_panel_dev_config_t panel_cfg = {};
    panel_cfg.reset_gpio_num = GPIO_NUM_NC;
    panel_cfg.bits_per_pixel = 1;

    esp_lcd_panel_ssd1306_config_t vendor_cfg = {};
    vendor_cfg.height = 64;
    panel_cfg.vendor_config = &vendor_cfg;

    esp_lcd_panel_handle_t panel = nullptr;
    ESP_ERROR_CHECK(esp_lcd_new_panel_sh1106(io, &panel_cfg, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

    // 4) 作为 LVGL 的第二块显示设备
    lvgl_port_display_cfg_t disp_cfg = {};
    disp_cfg.io_handle = io;
    disp_cfg.panel_handle = panel;
    disp_cfg.control_handle = nullptr;
    disp_cfg.buffer_size = 128 * 64;
    disp_cfg.double_buffer = false;
    disp_cfg.hres = 128;
    disp_cfg.vres = 64;
    disp_cfg.monochrome = true;
    disp_cfg.rotation.swap_xy = false;
    disp_cfg.rotation.mirror_x = false;
    disp_cfg.rotation.mirror_y = false;
    disp_cfg.flags.buff_dma = 1;
    disp_cfg.flags.buff_spiram = 0;
    disp_cfg.flags.sw_rotate = 0;
    disp_cfg.flags.full_refresh = 0;
    disp_cfg.flags.direct_mode = 0;

    s_disp = lvgl_port_add_disp(&disp_cfg);
    if (s_disp == nullptr) {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return;
    }

    // 5) 界面和刷新都交给 LVGL 任务，别在构造函数里裸调
    lv_timer_create(TimerCallback, 500, nullptr);
    ESP_LOGI(TAG, "second display ready");
}
