#include "appliance_panel.h"

#include <lvgl.h>
#include <esp_log.h>
#include <cstdio>
#include <cstring>

#include "appliance_controller.h"

LV_FONT_DECLARE(BUILTIN_TEXT_FONT);

static const char* TAG = "AppliancePanel";

namespace {

constexpr int kCount  = 4;
constexpr int kPanelH = 34;            // 家电区高度
constexpr int kAiH    = 64 - kPanelH;  // 小智区高度 = 30

const char* kNames[kCount] = {"电视", "空调", "台灯", "风扇"};  // 与控制器索引一致

ApplianceController* s_appliance = nullptr;
lv_obj_t* s_box = nullptr;
lv_obj_t* s_labels[kCount] = {nullptr};
bool s_layout_done = false;

// 上半屏：左侧 WiFi + 时间竖排，右侧小智表情
bool ShrinkAiUi() {
    lv_obj_t* screen = lv_screen_active();
    if (screen == nullptr) return false;

    uint32_t n = lv_obj_get_child_count(screen);

    // 找到 128x64 的主容器
    lv_obj_t* container = nullptr;
    for (uint32_t i = 0; i < n; ++i) {
        lv_obj_t* c = lv_obj_get_child(screen, i);
        if (c && lv_obj_get_width(c) == 128 && lv_obj_get_height(c) == 64) {
            container = c;
            break;
        }
    }
    if (container == nullptr) return false;

    // 1) 主容器压到上半屏
    lv_obj_set_height(container, kAiH);
    lv_obj_align(container, LV_ALIGN_TOP_MID, 0, 0);

    // 2) 顶部图标栏脱离排版，缩成左上角 44x14，只留 WiFi
    lv_obj_t* top_bar = lv_obj_get_child(container, 0);
    if (top_bar) {
        lv_obj_add_flag(top_bar, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_size(top_bar, 44, 14);
        lv_obj_set_pos(top_bar, 0, 0);
        lv_obj_set_style_pad_all(top_bar, 0, 0);
        // 第 1 个子对象是右侧图标组（电量/静音），隐藏掉，只保留 WiFi
        uint32_t m = lv_obj_get_child_count(top_bar);
        for (uint32_t j = 1; j < m; ++j) {
            lv_obj_add_flag(lv_obj_get_child(top_bar, j), LV_OBJ_FLAG_HIDDEN);
        }
    }

    // 3) 时间挪到 WiFi 下面的左上角
    for (uint32_t i = 0; i < n; ++i) {
        lv_obj_t* c = lv_obj_get_child(screen, i);
        if (c && c != container && lv_obj_get_width(c) == 128 && lv_obj_get_height(c) == 16) {
            lv_obj_set_size(c, 44, 16);
            lv_obj_align(c, LV_ALIGN_TOP_LEFT, 0, 14);
            uint32_t m = lv_obj_get_child_count(c);
            for (uint32_t j = 0; j < m; ++j) {
                lv_obj_set_width(lv_obj_get_child(c, j), 44);
            }
        }
    }

    // 4) 表情推到右侧：内容区左边让出 44px
    lv_obj_t* content = lv_obj_get_child(container, 1);
    if (content) {
        lv_obj_set_style_pad_all(content, 0, 0);
        lv_obj_set_style_pad_left(content, 44, 0);
        lv_obj_set_style_flex_main_place(content, LV_FLEX_ALIGN_CENTER, 0);
        lv_obj_t* content_left = lv_obj_get_child(content, 0);
        if (content_left) {
            lv_obj_t* emotion = lv_obj_get_child(content_left, 0);
            if (emotion) lv_obj_set_style_pad_top(emotion, 0, 0);
        }
    }

    ESP_LOGI(TAG, "AI UI shrunk to %d px", kAiH);
    return true;
}

void CreateBox() {
    s_box = lv_obj_create(lv_screen_active());
    lv_obj_set_size(s_box, 128, kPanelH);
    lv_obj_align(s_box, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_set_style_bg_color(s_box, lv_color_white(), 0);   // 1bit 反色屏：white = 灭 = 黑底
    lv_obj_set_style_bg_opa(s_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_box, 0, 0);
    lv_obj_set_style_radius(s_box, 0, 0);
    lv_obj_set_style_pad_all(s_box, 0, 0);
    lv_obj_set_style_pad_row(s_box, 0, 0);
    lv_obj_set_style_pad_column(s_box, 2, 0);
    lv_obj_clear_flag(s_box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_set_flex_flow(s_box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(s_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (int i = 0; i < kCount; ++i) {
        lv_obj_t* label = lv_label_create(s_box);
        lv_obj_set_size(label, 62, kPanelH / 2);
        lv_obj_set_style_text_font(label, &BUILTIN_TEXT_FONT, 0);
        lv_obj_set_style_text_color(label, lv_color_black(), 0);   // black = 亮
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_all(label, 0, 0);
        lv_label_set_text(label, "");
        s_labels[i] = label;
    }
    ESP_LOGI(TAG, "panel created");
}

void UpdateLabels() {
    for (int i = 0; i < kCount; ++i) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%s:%s", kNames[i], s_appliance->GetPower(i) ? "开" : "关");
        if (strcmp(lv_label_get_text(s_labels[i]), buf) != 0) {
            lv_label_set_text(s_labels[i], buf);
        }
    }
}

void TimerCallback(lv_timer_t*) {
    if (!s_layout_done) {
        s_layout_done = ShrinkAiUi();     // 等 SetupUI 把原始界面建好之后再做一次
    }
    if (s_box == nullptr || !lv_obj_is_valid(s_box)) {
        CreateBox();
    }
    lv_obj_move_foreground(s_box);
    if (s_appliance) UpdateLabels();
}

}  // namespace

void AppliancePanel::Init(ApplianceController* appliance) {
    s_appliance = appliance;
    lv_timer_create(TimerCallback, 500, nullptr);
    ESP_LOGI(TAG, "panel timer started");
}

void AppliancePanel::Refresh() {
    if (s_appliance) UpdateLabels();
}
