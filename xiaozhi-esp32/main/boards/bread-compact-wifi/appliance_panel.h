#pragma once

#include "appliance_controller.h"

class AppliancePanel {
public:
    static void Init(ApplianceController* appliance);
    static void Refresh();
};
