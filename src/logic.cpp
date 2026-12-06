#include "logic.h"
#include "global.h"
#include "device_settings.h"
#include "task_network_setup.h"

char CORRECT_PASSWORD[7] = "123456";

// Hàm tiện ích để reset trạng thái nhập liệu (BÊN TRONG MUTEX)
void reset_input_unsafe() {
    g_passwordIndex = 0;
    memset(g_enteredPassword, 0, sizeof(g_enteredPassword));
}

void logic_task(void *pvParameters) {
    char pendingNewPassword[7] = {0};
    unsigned long changeMessageStart = 0;
    uint32_t wifiSession = 0;
    bool wifiDisplayDismissed = false;
    SystemState stateBeforeWifi = INITIAL;
    while (1) {
        NetworkSetupDisplay wifiDisplay;
        if (network_setup_get_display(wifiDisplay)) {
            xSemaphoreTake(g_logicMutex, portMAX_DELAY);
            if (wifiSession != wifiDisplay.session) {
                wifiSession = wifiDisplay.session;
                wifiDisplayDismissed = false;
            }
            if (!wifiDisplay.active) {
                wifiDisplayDismissed = false;
                if (g_systemState == WIFI_SETUP) g_systemState = stateBeforeWifi;
            } else if (!wifiDisplayDismissed && (g_systemState == INITIAL || g_systemState == LOCKED)) {
                stateBeforeWifi = g_systemState;
                g_systemState = WIFI_SETUP;
            }
            xSemaphoreGive(g_logicMutex);
        }
        bool savePasswordRequested = false;
        char passwordToSave[7] = {0};
        // === PHẦN 1: XỬ LÝ PHÍM BẤM ===
        bool keyReadyLocal = false;
        char newKeyLocal = 0;
        
        // Dùng g_logicMutex
        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            keyReadyLocal = g_keyReady;
            newKeyLocal = g_newKey;
            if (keyReadyLocal) g_keyReady = false; // Tiêu thụ phím
            xSemaphoreGive(g_logicMutex);
        } else {
            keyReadyLocal = false;
            newKeyLocal = 0;
        }

        // Chỉ xử lý khi có phím mới
        if (keyReadyLocal) {
            SystemState stateLocal;
            // Đọc trạng thái (dùng g_logicMutex)
            if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                stateLocal = g_systemState;
                xSemaphoreGive(g_logicMutex);
            } else {
                stateLocal = (SystemState)-1; // -1 = không đọc được
            }

            switch (stateLocal) {
                case WIFI_SETUP:
                    if (newKeyLocal == 'C' || newKeyLocal == 'D' || newKeyLocal == '*') {
                        xSemaphoreTake(g_logicMutex, portMAX_DELAY);
                        if (g_systemState == WIFI_SETUP) {
                            wifiDisplayDismissed = true;
                            reset_input_unsafe();
                            if (newKeyLocal == 'D') {
                                memset(pendingNewPassword, 0, sizeof(pendingNewPassword));
                                g_systemState = CHANGE_PASSWORD_OLD;
                            } else g_systemState = newKeyLocal == 'C' ? LOCKED : stateBeforeWifi;
                        }
                        xSemaphoreGive(g_logicMutex);
                    }
                    break;
                case INITIAL:
                    if (newKeyLocal == 'D') {
                        if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                            if (g_systemState == stateLocal) {
                                reset_input_unsafe();
                                memset(pendingNewPassword, 0, sizeof(pendingNewPassword));
                                g_systemState = CHANGE_PASSWORD_OLD;
                            }
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    if (newKeyLocal == 'C') { 
                        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                            g_systemState = LOCKED; 
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    break;

                case LOCKED:
                    if (newKeyLocal == 'D') {
                        if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                            if (g_systemState == stateLocal) {
                                reset_input_unsafe();
                                memset(pendingNewPassword, 0, sizeof(pendingNewPassword));
                                g_systemState = CHANGE_PASSWORD_OLD;
                            }
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    if (newKeyLocal >= '0' && newKeyLocal <= '9') {
                        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                            reset_input_unsafe();
                            g_enteredPassword[g_passwordIndex++] = newKeyLocal;
                            g_systemState = ENTERING_PASSWORD;
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    if (newKeyLocal == 'C'){
                        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                            g_systemState = INITIAL;
                            reset_input_unsafe();
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    if (newKeyLocal == 'A'){
                        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                            g_systemState = ERROR;
                            reset_input_unsafe(); 
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    break;

                case ENTERING_PASSWORD:
                    if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                        if (g_passwordIndex < 6 && newKeyLocal >= '0' && newKeyLocal <= '9') {
                            g_enteredPassword[g_passwordIndex++] = newKeyLocal;
                        } else if (g_passwordIndex == 6 && newKeyLocal == '#') {
                            g_systemState = CHECKING_PASSWORD;
                        } else if (newKeyLocal == '*') {
                            reset_input_unsafe();
                            g_systemState = LOCKED;
                        }
                        xSemaphoreGive(g_logicMutex);
                    }
                    break;
                case CHANGE_PASSWORD_OLD:
                case CHANGE_PASSWORD_NEW:
                case CHANGE_PASSWORD_CONFIRM:
                    if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                        if (g_systemState != stateLocal) {
                            xSemaphoreGive(g_logicMutex);
                            break;
                        }
                        if (newKeyLocal == '*') {
                            reset_input_unsafe();
                            memset(pendingNewPassword, 0, sizeof(pendingNewPassword));
                            g_systemState = LOCKED;
                        } else if (newKeyLocal >= '0' && newKeyLocal <= '9' && g_passwordIndex < 6) {
                            g_enteredPassword[g_passwordIndex++] = newKeyLocal;
                        } else if (newKeyLocal == '#' && g_passwordIndex == 6) {
                            if (stateLocal == CHANGE_PASSWORD_OLD) {
                                if (strcmp(g_enteredPassword, CORRECT_PASSWORD) == 0) {
                                    g_systemState = CHANGE_PASSWORD_NEW;
                                } else {
                                    g_wrongAttempts++;
                                    g_systemState = g_wrongAttempts >= 3 ? SYSTEM_LOCKED_DOWN : INCORRECT_PASSWORD;
                                    if (g_wrongAttempts >= 3) g_lockoutTimer = 50;
                                }
                            } else if (stateLocal == CHANGE_PASSWORD_NEW) {
                                memcpy(pendingNewPassword, g_enteredPassword, sizeof(pendingNewPassword));
                                g_systemState = CHANGE_PASSWORD_CONFIRM;
                            } else if (strcmp(g_enteredPassword, pendingNewPassword) == 0) {
                                memcpy(passwordToSave, pendingNewPassword, sizeof(passwordToSave));
                                g_systemState = CHANGE_PASSWORD_SAVING;
                                savePasswordRequested = true;
                            } else {
                                g_systemState = PASSWORD_MISMATCH;
                                changeMessageStart = millis();
                            }
                            reset_input_unsafe();
                        }
                        xSemaphoreGive(g_logicMutex);
                    }
                    break;

                default:
                    if (newKeyLocal == '*') {
                        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                            reset_input_unsafe();
                            g_systemState = LOCKED;
                            xSemaphoreGive(g_logicMutex);
                        }
                    }
                    break;
            }
        }
        
        // === PHẦN 2: XỬ LÝ LOGIC (TIMER, KIỂM TRA) ===
        // Write NVS outside g_logicMutex, then show the result only if this flow is still active.
        if (savePasswordRequested) {
            bool saved = device_settings_save_password(passwordToSave);
            memset(passwordToSave, 0, sizeof(passwordToSave));
            memset(pendingNewPassword, 0, sizeof(pendingNewPassword));
            xSemaphoreTake(g_logicMutex, portMAX_DELAY);
            if (g_systemState == CHANGE_PASSWORD_SAVING) {
                g_systemState = saved ? PASSWORD_CHANGED : PASSWORD_SAVE_FAILED;
                if (saved) g_wrongAttempts = 0;
                changeMessageStart = millis();
            }
            xSemaphoreGive(g_logicMutex);
        }

        SystemState currentState;
        if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            currentState = g_systemState;
            xSemaphoreGive(g_logicMutex);
        } else {
            currentState = (SystemState)-1; // Không đọc được
        }

        switch (currentState) {
            case PASSWORD_CHANGED:
            case PASSWORD_MISMATCH:
            case PASSWORD_SAVE_FAILED:
                if (millis() - changeMessageStart >= 2000) {
                    if (xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                        if (g_systemState == currentState) g_systemState = LOCKED;
                        xSemaphoreGive(g_logicMutex);
                    }
                }
                break;
            case CHECKING_PASSWORD: {
                char localEntered[7] = {0};
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                    memcpy(localEntered, g_enteredPassword, sizeof(localEntered));
                    reset_input_unsafe(); // Reset luôn ở đây
                    g_unlockSource = "Mật khẩu Keypad";
                    xSemaphoreGive(g_logicMutex);
                } else {
                    break; 
                }

                if (strcmp(localEntered, CORRECT_PASSWORD) == 0) {
                    if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                        g_systemState = UNLOCKED;
                        g_wrongAttempts = 0;
                        xSemaphoreGive(g_logicMutex);
                    }
                } else {
                    if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                        g_wrongAttempts++;
                        if (g_wrongAttempts >= 3) {
                            g_systemState = SYSTEM_LOCKED_DOWN;
                            g_lockoutTimer = 50;
                        } else {
                            g_systemState = INCORRECT_PASSWORD;
                        }
                        xSemaphoreGive(g_logicMutex);
                    }
                }
                break;
            }

            // SỬA LẠI CASE UNLOCKED ĐỂ DÙNG SEMAPHORE
            case UNLOCKED: {
                // Mở cửa
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_doorState = true;
                    //g_unlockSource = "Mật khẩu Keypad";
                    xSemaphoreGive(g_logicMutex);
                }
                xSemaphoreGive(g_doorSemaphore); // BÁO HIỆU CHO DOOR_TASK

                vTaskDelay(pdMS_TO_TICKS(5000)); // Chờ 5 giây

                // Đóng cửa
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_doorState = false;
                    g_systemState = INITIAL;
                    xSemaphoreGive(g_logicMutex);
                }
                xSemaphoreGive(g_doorSemaphore); // BÁO HIỆU CHO DOOR_TASK
                
                break;
            }

            case INCORRECT_PASSWORD:
                vTaskDelay(pdMS_TO_TICKS(2000));
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_systemState = LOCKED;
                    xSemaphoreGive(g_logicMutex);
                }
                break;

            // SỬA LẠI CASE NÀY ĐỂ FIX BUG (XÓA ELSE)
            case SYSTEM_LOCKED_DOWN: {
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_wrongAttempts = 0; // Chỉ reset khi lấy được mutex
                    xSemaphoreGive(g_logicMutex);
                }
                
                while (true) {
                    int timerLocal = 0;
                    if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                        timerLocal = g_lockoutTimer;
                        xSemaphoreGive(g_logicMutex);
                    }
                    
                    if (timerLocal <= 0) break; // Hết giờ

                    vTaskDelay(pdMS_TO_TICKS(1000)); // Chờ 1 giây
                    
                    if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                        g_lockoutTimer--; // Chỉ trừ khi lấy được mutex
                        xSemaphoreGive(g_logicMutex);
                    }
                }
                
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_lockoutTimer = 50; // Reset lại timer
                    g_systemState = INITIAL;
                    xSemaphoreGive(g_logicMutex);
                }
                break;
            }

            // SỬA LẠI CASE NÀY ĐỂ FIX BUG (XÓA ELSE)
            case ERROR:
                vTaskDelay(pdMS_TO_TICKS(2000));
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_systemState = SYSTEM_LOCKED_DOWN;
                    xSemaphoreGive(g_logicMutex);
                }
                break;
            case UNKNOWN_CARD:
                vTaskDelay(pdMS_TO_TICKS(2000));
                if (g_logicMutex != NULL && xSemaphoreTake(g_logicMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                    g_systemState = INITIAL;
                    xSemaphoreGive(g_logicMutex);
                }
                break;

            default:
                break;
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
