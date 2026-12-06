#ifndef DEVICE_SETTINGS_H
#define DEVICE_SETTINGS_H

#include <Arduino.h>

// Call in setup(), after mutex creation and before starting application tasks.
bool device_settings_begin();
bool device_settings_save_wifi(const String& ssid, const String& password);
bool device_settings_save_password(const char* password);
bool device_settings_verify_password(const String& password);

#endif
