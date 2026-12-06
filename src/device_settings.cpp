#include "device_settings.h"
#include "global.h"
#include <Preferences.h>
#include <ArduinoJson.h>

static Preferences settings;
static SemaphoreHandle_t settingsMutex = NULL;
static bool settingsReady = false;

static bool valid_password(const char* password) {
    if (password == NULL || strlen(password) != 6) return false;
    for (int i = 0; i < 6; i++) {
        if (password[i] < '0' || password[i] > '9') return false;
    }
    return true;
}

bool device_settings_begin() {
    settingsMutex = xSemaphoreCreateMutex();
    settingsReady = settingsMutex != NULL && settings.begin("door-settings", false);
    if (!settingsReady) return false;

    String savedPassword = settings.getString("door_pin", "");
    if (valid_password(savedPassword.c_str())) {
        memcpy(CORRECT_PASSWORD, savedPassword.c_str(), 7);
    }

    String wifi = settings.getString("wifi", "");
    if (wifi.length() > 0) {
        StaticJsonDocument<256> doc;
        if (!deserializeJson(doc, wifi) &&
            doc["ssid"].is<const char*>() && doc["password"].is<const char*>()) {
            String ssid = doc["ssid"].as<String>();
            String password = doc["password"].as<String>();
            if (ssid.length() > 0 && ssid.length() <= 32 && password.length() <= 64) {
                WIFI_SSID = ssid;
                WIFI_PASS = password;
            }
        }
    }
    return true;
}

bool device_settings_save_wifi(const String& ssid, const String& password) {
    if (!settingsReady || ssid.length() == 0 || ssid.length() > 32 ||
        password.length() > 64 || (password.length() > 0 && password.length() < 8)) return false;

    StaticJsonDocument<256> doc;
    doc["ssid"] = ssid;
    doc["password"] = password;
    String wifi;
    serializeJson(doc, wifi);
    if (doc.overflowed() || xSemaphoreTake(settingsMutex, pdMS_TO_TICKS(500)) != pdTRUE) return false;
    bool saved = settings.putString("wifi", wifi) == wifi.length();
    xSemaphoreGive(settingsMutex);
    if (saved) {
        // Wi-Fi settings are updated only by the network setup task.
        WIFI_SSID = ssid;
        WIFI_PASS = password;
    }
    return saved;
}

bool device_settings_save_password(const char* password) {
    if (!settingsReady || !valid_password(password) ||
        xSemaphoreTake(settingsMutex, pdMS_TO_TICKS(500)) != pdTRUE) return false;
    bool saved = settings.putString("door_pin", password) == 6;
    xSemaphoreGive(settingsMutex);
    if (saved) {
        xSemaphoreTake(g_logicMutex, portMAX_DELAY);
        memcpy(CORRECT_PASSWORD, password, 7);
        xSemaphoreGive(g_logicMutex);
    }
    return saved;
}

bool device_settings_verify_password(const String& password) {
    if (password.length() != 6 ||
        xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    bool matches = strcmp(password.c_str(), CORRECT_PASSWORD) == 0;
    xSemaphoreGive(g_logicMutex);
    return matches;
}
