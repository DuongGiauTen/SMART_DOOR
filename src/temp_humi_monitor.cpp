/* --- src/temp_humi_monitor.cpp (ĐÃ SỬA LỖI) --- */
#include "temp_humi_monitor.h"
#include "global.h"
#include "lcd.h" // Để in debug nếu cần
DHT20 dht20;

void read_real_sensors() {
    if (millis() - dht20.lastRead() < 1000 || !dht20.isConnected()) return;
    if (dht20.requestData() != 0) return;

    // DHT20::read() in the bundled library waits forever if busy never clears.
    const unsigned long startedAt = millis();
    while (dht20.isMeasuring()) {
        if (millis() - startedAt >= 250) return;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (dht20.readData() != 7 || dht20.convert() != DHT20_OK) return;

    float temperature = dht20.getTemperature();
    float humidity = dht20.getHumidity();

    if (xSemaphoreTake(g_sensorMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    glob_temperature = temperature;
    glob_humidity = humidity;
    xSemaphoreGive(g_sensorMutex);
    
    // In ra Serial để kiểm tra
    if (g_serialMutex != NULL && xSemaphoreTake(g_serialMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        Serial.print("Humi: "); Serial.print(humidity);
        Serial.print("%  Temp: "); Serial.print(temperature);
        Serial.println("°C");
        xSemaphoreGive(g_serialMutex);
    }
}

void temp_humi_monitor(void *pvParameters) {
    // Chờ cảm biến ổn định
    vTaskDelay(pdMS_TO_TICKS(2000));

    while (1) {
        read_real_sensors();
        float temp = glob_temperature;
        float humi = glob_humidity;


        // === LOGIC CẬP NHẬT BIẾN TOÀN CỤC (CHO ĐÈN LED) ===
        TemperState newTempState;
        if (temp < 25.0) newTempState = TEMP_LOW;
        else if (temp < 30.0) newTempState = TEMP_MEDIUM;
        else newTempState = TEMP_HIGH;

        HumiState newHumiState;
        if (humi < 65.0) newHumiState = HUMI_LOW;
        else if (humi < 70.0) newHumiState = HUMI_MEDIUM;
        else newHumiState = HUMI_HIGH;

        bool tempChanged = false;
        bool humiChanged = false;

        if (g_sensorMutex != NULL && xSemaphoreTake(g_sensorMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (newTempState != g_temperState) {
                g_temperState = newTempState;
                tempChanged = true;
            }
            if (newHumiState != g_humiState) {
                g_humiState = newHumiState;
                humiChanged = true;
            }
            xSemaphoreGive(g_sensorMutex); 
        }

        // Gửi tín hiệu cho đèn LED Blinky
        if (tempChanged) xSemaphoreGive(xTempSemaphore);
        if (humiChanged) xSemaphoreGive(xHumiSemaphore);

        vTaskDelay(pdMS_TO_TICKS(500)); // Kiểm tra mỗi 0.5 giây
    }
}