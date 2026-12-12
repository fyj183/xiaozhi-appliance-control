#pragma once

#include <string>
#include "mqtt_client.h"
#include "appliance_controller.h"

class WebMqtt {
public:
    explicit WebMqtt(ApplianceController* appliance);
    void Start();

private:
    static void EventHandler(void* arg, esp_event_base_t base, int32_t id, void* data);
    void OnConnected();
    void OnData(const char* data, int len);
    void PublishState();
    void InitClient();
    static void StartTask(void* arg);


    ApplianceController* appliance_;
    esp_mqtt_client_handle_t client_ = nullptr;
    std::string client_id_;
    std::string cmd_topic_;
    std::string state_topic_;
};
