#include "task_network_setup.h"
#include "device_settings.h"
#include "network_setup_page.h"
#include "global.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>

#ifndef SSID_AP
#define SSID_AP "ESP32 setup"
#endif
#ifndef PASS_AP
#define PASS_AP "12345678"
#endif

static NetworkSetupDisplay setupDisplay;

bool network_setup_get_display(NetworkSetupDisplay& display) {
    if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(20)) != pdTRUE) return false;
    display = setupDisplay;
    xSemaphoreGive(g_logicMutex);
    return true;
}

static void show_setup(const String& first, const String& second, bool newSession = false) {
    if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    if (newSession || !setupDisplay.active) setupDisplay.session++;
    setupDisplay.active = true;
    memset(setupDisplay.line1, ' ', 16);
    memset(setupDisplay.line2, ' ', 16);
    memcpy(setupDisplay.line1, first.c_str(), min((size_t)16, (size_t)first.length()));
    memcpy(setupDisplay.line2, second.c_str(), min((size_t)16, (size_t)second.length()));
    setupDisplay.line1[16] = setupDisplay.line2[16] = 0;
    xSemaphoreGive(g_logicMutex);
}

static void hide_setup() {
    if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    setupDisplay.active = false;
    xSemaphoreGive(g_logicMutex);
}

void task_network_setup(void *pvParameters) {
    WebServer server(80);
    DNSServer dns;
    bool apStarted = false;
    bool wasConnected = false;
    bool applySettings = false;
    bool manualAP = false;
    bool bootHandled = false;
    bool connectingFromPortal = false;
    bool resultVisible = false;
    bool apAttempted = false;
    unsigned int wrongPins = 0;
    unsigned long offlineSince = millis();
    unsigned long lastRetry = millis();
    unsigned long applyAt = 0, manualAt = 0, bootAt = 0, authBlockedAt = 0;
    unsigned long connectStartedAt = 0, resultAt = 0, lastApAttempt = 0;

    pinMode(0, INPUT_PULLUP);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(WIFI_STA);
    if (!WIFI_SSID.isEmpty()) WiFi.begin(WIFI_SSID.c_str(), WIFI_PASS.c_str());

    auto startAP = [&]() {
        if (apStarted) return;
        if (apAttempted && millis() - lastApAttempt < 3000) return;
        apAttempted = true;
        lastApAttempt = millis();
        show_setup("WiFi setup", "Starting AP...", true);
        WiFi.mode(WIFI_AP_STA);
        String apName = String(SSID_AP);
        String apPassword = String(PASS_AP);
        if (!WiFi.softAP(apName.c_str(), apPassword.c_str())) {
            show_setup("AP start failed", "Hold BOOT retry");
            Serial.println("[Network] Cannot start setup AP.");
            return;
        }
        apStarted = true;
        dns.start(53, "*", WiFi.softAPIP());
        show_setup("AP: " + apName, WiFi.softAPIP().toString());
        Serial.print("[Network] Setup AP: ");
        Serial.println(apName);
        Serial.println("[Network] Open http://192.168.4.1");
    };

    auto reply = [&](int status, const char* message) {
        StaticJsonDocument<256> doc;
        doc["message"] = message;
        String body;
        serializeJson(doc, body);
        server.sendHeader("Cache-Control", "no-store");
        server.send(status, "application/json; charset=utf-8", body);
    };

    server.on("/", HTTP_GET, [&]() {
        server.sendHeader("Cache-Control", "no-store");
        server.send_P(200, "text/html; charset=utf-8", NETWORK_SETUP_PAGE);
    });
    server.on("/status", HTTP_GET, [&]() {
        StaticJsonDocument<256> doc;
        doc["connected"] = WiFi.status() == WL_CONNECTED;
        doc["ssid"] = WIFI_SSID;
        doc["ip"] = WiFi.localIP().toString();
        String body;
        serializeJson(doc, body);
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json; charset=utf-8", body);
    });
    const char* headers[] = {"Origin"};
    server.collectHeaders(headers, 1);
    server.on("/wifi", HTTP_POST, [&]() {
        unsigned long now = millis();
        if (wrongPins >= 3 && now - authBlockedAt < 30000) {
            reply(429, "Nhập sai nhiều lần. Hãy đợi 30 giây.");
            return;
        }
        if (wrongPins >= 3) wrongPins = 0;
        if (server.hasHeader("Origin") && server.header("Origin") != "http://" + server.hostHeader()) {
            reply(403, "Yêu cầu không hợp lệ.");
            return;
        }
        if (!device_settings_verify_password(server.arg("door_pin"))) {
            if (++wrongPins >= 3) authBlockedAt = now;
            reply(403, "Mật khẩu cửa hiện tại không đúng.");
            return;
        }
        wrongPins = 0;
        String ssid = server.arg("ssid");
        String password = server.arg("password");
        if (server.arg("open_wifi") == "on") password = "";
        else if (password.isEmpty() && ssid == WIFI_SSID) password = WIFI_PASS;
        else if (password.isEmpty()) {
            reply(400, "Nhập mật khẩu Wi-Fi hoặc chọn mạng không có mật khẩu.");
            return;
        }
        if (password.length() == 64) {
            for (int i = 0; i < 64; i++) {
                if (!isxdigit((unsigned char)password[i])) {
                    reply(400, "Mật khẩu 64 ký tự phải là khóa PSK dạng hexa.");
                    return;
                }
            }
        }
        if (!device_settings_save_wifi(ssid, password)) {
            reply(400, "Không lưu được. Kiểm tra SSID và mật khẩu Wi-Fi (8–64 ký tự).");
            return;
        }
        reply(200, "Đã lưu. Thiết bị đang thử kết nối Wi-Fi mới.");
        applySettings = true;
        applyAt = now;
        connectingFromPortal = false;
        resultVisible = false;
        show_setup("WiFi connecting", "Please wait...", true);
    });
    server.onNotFound([&]() {
        String target = apStarted ? "http://192.168.4.1/" : "http://" + WiFi.localIP().toString() + "/";
        server.sendHeader("Location", target, true);
        server.send(302, "text/plain", "");
    });
    server.begin();

    while (true) {
        unsigned long now = millis();
        if (digitalRead(0) == LOW) {
            if (bootAt == 0) {
                bootAt = now;
                resultVisible = false;
                show_setup("Hold BOOT 3s", "WiFi setup", true);
            }
            if (!bootHandled && now - bootAt >= 3000) {
                manualAP = true;
                manualAt = now;
                bootHandled = true;
                apAttempted = false;
                resultVisible = false;
                startAP();
                if (apStarted) show_setup("AP: " + String(SSID_AP), WiFi.softAPIP().toString());
            }
        } else {
            if (bootAt != 0 && !bootHandled) {
                if (apStarted) show_setup("AP: " + String(SSID_AP), WiFi.softAPIP().toString());
                else hide_setup();
            }
            bootAt = 0;
            bootHandled = false;
        }

        if (applySettings && now - applyAt >= 500) {
            applySettings = false;
            manualAP = false;
            WiFi.disconnect(false, false);
            WiFi.begin(WIFI_SSID.c_str(), WIFI_PASS.c_str());
            offlineSince = lastRetry = now;
            connectingFromPortal = true;
            connectStartedAt = now;
        }

        bool connected = WiFi.status() == WL_CONNECTED;
        isWifiConnected = connected;
        if (connected && !wasConnected) {
            xSemaphoreGive(xBinarySemaphoreInternet);
            Serial.print("[Network] STA connected. IP: ");
            Serial.println(WiFi.localIP());
        }
        if (!connected && wasConnected) {
            offlineSince = now;
            xSemaphoreTake(xBinarySemaphoreInternet, 0);
            if (resultVisible) {
                resultVisible = false;
                hide_setup();
            }
        }
        wasConnected = connected;

        if (manualAP && now - manualAt >= 300000) manualAP = false;
        if (manualAP || (!connected && (WIFI_SSID.isEmpty() || now - offlineSince >= 15000))) startAP();
        if (apStarted && connected && !manualAP) {
            dns.stop();
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_STA);
            apStarted = false;
            show_setup("WiFi connected", WiFi.localIP().toString());
            resultVisible = true;
            resultAt = now;
            Serial.println("[Network] Setup AP stopped.");
        }
        if (connectingFromPortal && connected && !applySettings) {
            connectingFromPortal = false;
            show_setup("WiFi connected", WiFi.localIP().toString());
            resultVisible = true;
            resultAt = now;
        } else if (connectingFromPortal && now - connectStartedAt >= 15000) {
            connectingFromPortal = false;
            show_setup("WiFi failed", "192.168.4.1");
            resultVisible = true;
            resultAt = now;
        }
        if (resultVisible && now - resultAt >= 5000) {
            resultVisible = false;
            if (apStarted) show_setup("AP: " + String(SSID_AP), WiFi.softAPIP().toString());
            else hide_setup();
        }
        if (!connected && !WIFI_SSID.isEmpty() && now - lastRetry >= 15000) {
            lastRetry = now;
            WiFi.reconnect();
        }
        if (apStarted) dns.processNextRequest();
        server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
