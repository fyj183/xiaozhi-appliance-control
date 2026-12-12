#ifndef _APPLIANCE_CONTROLLER_H_
#define _APPLIANCE_CONTROLLER_H_

#include <driver/gpio.h>
#include <string>

class ApplianceController {
public:
    ApplianceController();
    void SetPower(int index, bool on);
    bool GetPower(int index) const { return state_[index]; }
    bool SetPowerByIndex(int index, bool on);
    bool GetPowerByIndex(int index) const;
    int  GetDeviceCount() const { return kCount; }


private:
    static constexpr int kCount = 4;
    const char* names_[kCount] = {"电视", "空调", "台灯", "风扇"};
    gpio_num_t relay_gpio_[kCount];
    gpio_num_t led_gpio_[kCount];
    bool state_[kCount] = {false, false, false, false};

    void RegisterMcpTools();
    int FindIndex(const std::string& text) const;
};

#endif  // _APPLIANCE_CONTROLLER_H_
