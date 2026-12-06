#ifndef TASK_NETWORK_SETUP_H
#define TASK_NETWORK_SETUP_H

#include <stdint.h>

struct NetworkSetupDisplay {
    bool active = false;
    uint32_t session = 0;
    char line1[17] = {};
    char line2[17] = {};
};

// Protected by the existing g_logicMutex; network task publishes, logic/LCD read.
bool network_setup_get_display(NetworkSetupDisplay& display);

// Owns Wi-Fi STA/AP, captive DNS and setup HTTP. Started once with xTaskCreate.
// AP credentials use SSID_AP/PASS_AP; hold BOOT for 3 seconds to reopen setup.
void task_network_setup(void *pvParameters);

#endif
