#include "appliance_controller.h"
#include "config.h"
#include "mcp_server.h"
#include <esp_log.h>
#include <cctype>

#define TAG "Appliance"

ApplianceController::ApplianceController()
    : relay_gpio_{RELAY_TV_GPIO, RELAY_AC_GPIO, RELAY_LAMP_GPIO, RELAY_FAN_GPIO},
      led_gpio_{LED_TV_GPIO, LED_AC_GPIO, LED_LAMP_GPIO, LED_FAN_GPIO} {
    for (int i = 0; i < kCount; i++) {
        gpio_config_t io = {};
        io.pin_bit_mask = (1ULL << relay_gpio_[i]) | (1ULL << led_gpio_[i]);
        io.mode = GPIO_MODE_OUTPUT;
        io.pull_up_en = GPIO_PULLUP_DISABLE;
        io.pull_down_en = GPIO_PULLDOWN_DISABLE;
        io.intr_type = GPIO_INTR_DISABLE;
        gpio_config(&io);
        SetPower(i, false);  // 上电默认全部关闭
    }
    RegisterMcpTools();
}

void ApplianceController::SetPower(int index, bool on) {
    if (index < 0 || index >= kCount) {
        return;
    }
    state_[index] = on;
    gpio_set_level(relay_gpio_[index], on ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL);
    gpio_set_level(led_gpio_[index], on ? LED_ACTIVE_LEVEL : !LED_ACTIVE_LEVEL);
    ESP_LOGI(TAG, "%s -> %s", names_[index], on ? "开" : "关");
}

int ApplianceController::FindIndex(const std::string& text) const {
    static const char* kAliases[kCount][4] = {
        {"电视", "tv", "television", nullptr},
        {"空调", "ac", "air conditioner", nullptr},
        {"台灯", "灯", "lamp", "light"},
        {"风扇", "fan", nullptr, nullptr},
    };
    std::string lower = text;
    for (auto& c : lower) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (int i = 0; i < kCount; i++) {
        for (int j = 0; j < 4 && kAliases[i][j] != nullptr; j++) {
            if (lower.find(kAliases[i][j]) != std::string::npos) {
                return i;
            }
        }
    }
    return -1;
}

void ApplianceController::RegisterMcpTools() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool(
        "self.appliance.set_power",
        "打开或关闭一个家电。device 只能是：电视、空调、台灯、风扇；"
        "power 为 true 表示打开，false 表示关闭。",
        PropertyList({
            Property("device", kPropertyTypeString).SetMaxLength(16),
            Property("power", kPropertyTypeBoolean),
        }),
        [this](const PropertyList& properties) -> ToolResult {
            std::string device = properties["device"].value<std::string>();
            bool power = properties["power"].value<bool>();
            int index = FindIndex(device);
            if (index < 0) {
                return std::unexpected(std::string("没有找到该设备: ") + device);
            }
            SetPower(index, power);
            return std::string(names_[index]) + (power ? "已打开" : "已关闭");
        });

    mcp.AddTool("self.appliance.get_status", "查询电视、空调、台灯、风扇当前是开还是关。",
                PropertyList(), [this](const PropertyList&) -> ToolResult {
                    std::string result;
                    for (int i = 0; i < kCount; i++) {
                        result += names_[i];
                        result += state_[i] ? "：开　" : "：关　";
                    }
                    return result;
                });
}

bool ApplianceController::SetPowerByIndex(int index, bool on) {
    if (index < 0 || index >= kCount) {
        return false;
    }
    state_[index] = on;
    gpio_set_level(relay_gpio_[index], on ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL);
    gpio_set_level(led_gpio_[index],   on ? LED_ACTIVE_LEVEL   : !LED_ACTIVE_LEVEL);
    ESP_LOGI(TAG, "Appliance: %s -> %s", names_[index], on ? "开" : "关");
    return true;
}

bool ApplianceController::GetPowerByIndex(int index) const {
    if (index < 0 || index >= kCount) {
        return false;
    }
    return state_[index];
}
