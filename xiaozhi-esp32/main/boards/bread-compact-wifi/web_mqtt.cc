#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "web_mqtt.h"

#include <cstdio>
#include <cstring>
#include <esp_log.h>
#include <esp_random.h>

// ==== 只用改前缀这两个字串，设备端和网页必须一致 ====
#define MQTT_BROKER_URI  "mqtt://broker.emqx.io:1883"
#define TOPIC_PREFIX     "xz_9k3m7q2p"
// ==================================================

static const char* TAG = "WebMqtt";

// 顺序必须和 names_ 一致：电视/空调/台灯/风扇
static const char* kKeys[] = {"tv", "ac", "lamp", "fan"};
static const int   kKeyCount = 4;

WebMqtt::WebMqtt(ApplianceController* appliance) : appliance_(appliance) {
    cmd_topic_   = std::string(TOPIC_PREFIX) + "/cmd";
    state_topic_ = std::string(TOPIC_PREFIX) + "/state";
}

void WebMqtt::Start() {
    xTaskCreate(&WebMqtt::StartTask, "web_mqtt_start", 6144, this, 3, nullptr);
}

void WebMqtt::StartTask(void* arg) {
    auto* self = static_cast<WebMqtt*>(arg);
    ESP_LOGI(TAG, "waiting for network...");

    int waited = 0;
    while (true) {
        esp_netif_t* netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (netif != nullptr) {
            esp_netif_ip_info_t ip_info;
            if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK && ip_info.ip.addr != 0) {
                ESP_LOGI(TAG, "got ip " IPSTR ", starting mqtt", IP2STR(&ip_info.ip));
                break;
            }
        }
        if (waited % 10 == 0) {
            ESP_LOGI(TAG, "still waiting... (%d s)", waited / 2);
        }
        waited++;
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    self->InitClient();
    vTaskDelete(nullptr);
}

void WebMqtt::InitClient() {
    char suffix[12];
    snprintf(suffix, sizeof(suffix), "%08x", (unsigned)esp_random());
    client_id_ = std::string("xz-") + suffix;

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.uri           = MQTT_BROKER_URI;
    cfg.credentials.client_id        = client_id_.c_str();
    cfg.session.keepalive            = 30;
    cfg.network.reconnect_timeout_ms = 3000;
    cfg.buffer.size                  = 1024;
    cfg.buffer.out_size              = 1024;

    client_ = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(client_, MQTT_EVENT_ANY, EventHandler, this);
    esp_mqtt_client_start(client_);
    ESP_LOGI(TAG, "client_id=%s cmd=%s", client_id_.c_str(), cmd_topic_.c_str());
}


void WebMqtt::EventHandler(void* arg, esp_event_base_t base, int32_t id, void* data) {
    auto* self = static_cast<WebMqtt*>(arg);
    auto* ev   = static_cast<esp_mqtt_event_handle_t>(data);

    switch ((esp_mqtt_event_id_t)id) {
        case MQTT_EVENT_CONNECTED:
            self->OnConnected();
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "disconnected, will retry");
            break;
        case MQTT_EVENT_DATA:
            self->OnData(ev->data, ev->data_len);
            break;
        default:
            break;
    }
}

void WebMqtt::OnConnected() {
    ESP_LOGI(TAG, "connected to broker");
    esp_mqtt_client_subscribe(client_, cmd_topic_.c_str(), 1);
    PublishState();
}

void WebMqtt::OnData(const char* data, int len) {
    std::string msg(data, len);

    size_t begin = msg.find_first_not_of(" \r\n\t");
    if (begin == std::string::npos) return;
    size_t end = msg.find_last_not_of(" \r\n\t");
    msg = msg.substr(begin, end - begin + 1);

    size_t pos = msg.find(':');
    if (pos == std::string::npos) {
        ESP_LOGW(TAG, "bad payload: %s", msg.c_str());
        return;
    }

    std::string key = msg.substr(0, pos);
    std::string val = msg.substr(pos + 1);
    bool on = (val == "1" || val == "on" || val == "true");

    for (int i = 0; i < kKeyCount; i++) {
        if (key == kKeys[i]) {
            appliance_->SetPowerByIndex(i, on);
            PublishState();
            return;
        }
    }
    ESP_LOGW(TAG, "unknown device: %s", key.c_str());
}

void WebMqtt::PublishState() {
    char buf[96];
    snprintf(buf, sizeof(buf),
             "{\"tv\":%d,\"ac\":%d,\"lamp\":%d,\"fan\":%d}",
             appliance_->GetPowerByIndex(0) ? 1 : 0,
             appliance_->GetPowerByIndex(1) ? 1 : 0,
             appliance_->GetPowerByIndex(2) ? 1 : 0,
             appliance_->GetPowerByIndex(3) ? 1 : 0);
    esp_mqtt_client_publish(client_, state_topic_.c_str(), buf, 0, 1, 1);
}
