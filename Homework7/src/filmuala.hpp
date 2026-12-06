#pragma once

#include <cstdint>
#include <cstring>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_timer.h"

typedef uint8_t byte;

class LcdDisplay {
public:
    static constexpr int LCD_ROWS = 2;
    static constexpr int LCD_COLS = 16;

    byte SCREEN_BUFFER[LCD_ROWS][LCD_COLS];
    bool rotated;

    LcdDisplay(int rs, int e, int d4, int d5, int d6, int d7)
        : rotated(false),
          PIN_RS((gpio_num_t)rs),
          PIN_E((gpio_num_t)e),
          PIN_D4((gpio_num_t)d4),
          PIN_D5((gpio_num_t)d5),
          PIN_D6((gpio_num_t)d6),
          PIN_D7((gpio_num_t)d7),
          taskHandle(nullptr),
          hwTimer(nullptr),
          lastRotated(false),
          needFullRedraw(false),
          bufMux(portMUX_INITIALIZER_UNLOCKED),
          fsmMux(portMUX_INITIALIZER_UNLOCKED),
          qHead(0),
          qTail(0),
          fsmState(FSM_IDLE) {
        clearBuffer();
        memset(overrideEnabled, 0, sizeof(overrideEnabled));
        memset(overrideBitmaps, 0, sizeof(overrideBitmaps));
        memset(lastHwFrame, 0xFF, sizeof(lastHwFrame));
        for (int i = 0; i < 8; ++i) {
            cgramSlotTag[i] = 0xFFFF;
        }
    }

    void begin(int coreId = 1, uint32_t stackSize = 4096, UBaseType_t priority = 1) {
        gpio_num_t pins[6] = {PIN_RS, PIN_E, PIN_D4, PIN_D5, PIN_D6, PIN_D7};
        uint64_t mask = 0;
        for (int i = 0; i < 6; ++i) {
            mask |= (1ULL << pins[i]);
        }

        gpio_config_t io_conf = {};
        io_conf.intr_type = GPIO_INTR_DISABLE;
        io_conf.mode = GPIO_MODE_OUTPUT;
        io_conf.pin_bit_mask = mask;
        io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
        io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
        gpio_config(&io_conf);

        for (int i = 0; i < 6; ++i) {
            gpio_set_drive_capability(pins[i], GPIO_DRIVE_CAP_3);
        }

        gpio_set_level(PIN_RS, 0);
        gpio_set_level(PIN_E, 0);

        if (hwTimer == nullptr) {
            esp_timer_create_args_t timerArgs = {};
            timerArgs.callback = &LcdDisplay::timerTrampoline;
            timerArgs.arg = this;
            timerArgs.dispatch_method = ESP_TIMER_TASK;
            timerArgs.name = "lcd_fsm";
            esp_timer_create(&timerArgs, &hwTimer);
        }

        enqueueInit();
        lastRotated = rotated;
        needFullRedraw = false;

        if (taskHandle == nullptr) {
            xTaskCreatePinnedToCore(
                taskTrampoline,
                "lcd_worker",
                stackSize,
                this,
                priority,
                &taskHandle,
                coreId
            );
        }
    }

    void clearBuffer() {
        taskENTER_CRITICAL(&bufMux);
        for (int r = 0; r < LCD_ROWS; ++r) {
            for (int c = 0; c < LCD_COLS; ++c) {
                SCREEN_BUFFER[r][c] = ' ';
            }
        }
        taskEXIT_CRITICAL(&bufMux);
    }

    void clearRow(int row) {
        if (row < 0 || row >= LCD_ROWS) return;
        taskENTER_CRITICAL(&bufMux);
        for (int c = 0; c < LCD_COLS; ++c) {
            SCREEN_BUFFER[row][c] = ' ';
        }
        taskEXIT_CRITICAL(&bufMux);
    }

    void printAt(int row, int col, const char* text) {
        if (row < 0 || row >= LCD_ROWS || text == nullptr) return;
        taskENTER_CRITICAL(&bufMux);
        int c = col;
        while (*text && c < LCD_COLS) {
            if (c >= 0) {
                SCREEN_BUFFER[row][c] = (byte)(*text);
            }
            ++text;
            ++c;
        }
        taskEXIT_CRITICAL(&bufMux);
    }

    void setChar(int row, int col, byte asciiCode) {
        if (row < 0 || row >= LCD_ROWS || col < 0 || col >= LCD_COLS) return;
        taskENTER_CRITICAL(&bufMux);
        SCREEN_BUFFER[row][col] = asciiCode;
        taskEXIT_CRITICAL(&bufMux);
    }

    byte getChar(int row, int col) {
        if (row < 0 || row >= LCD_ROWS || col < 0 || col >= LCD_COLS) return ' ';
        taskENTER_CRITICAL(&bufMux);
        byte val = SCREEN_BUFFER[row][col];
        taskEXIT_CRITICAL(&bufMux);
        return val;
    }

    void setAsciiOverride(byte asciiCode, const byte glyph[8]) {
        taskENTER_CRITICAL(&bufMux);
        for (int i = 0; i < 8; ++i) {
            overrideBitmaps[asciiCode][i] = glyph[i] & 0b00011111;
        }
        overrideEnabled[asciiCode] = true;
        needFullRedraw = true;
        taskEXIT_CRITICAL(&bufMux);
    }

    bool getAsciiOverride(byte asciiCode, byte outGlyph[8]) {
        taskENTER_CRITICAL(&bufMux);
        if (!overrideEnabled[asciiCode]) {
            taskEXIT_CRITICAL(&bufMux);
            return false;
        }
        for (int i = 0; i < 8; ++i) {
            outGlyph[i] = overrideBitmaps[asciiCode][i];
        }
        taskEXIT_CRITICAL(&bufMux);
        return true;
    }

    void clearAsciiOverride(byte asciiCode) {
        taskENTER_CRITICAL(&bufMux);
        overrideEnabled[asciiCode] = false;
        needFullRedraw = true;
        taskEXIT_CRITICAL(&bufMux);
    }

    bool hasAsciiOverride(byte asciiCode) const {
        return overrideEnabled[asciiCode];
    }

    void setRotated(bool state) {
        rotated = state;
    }

    void toggleRotation() {
        rotated = !rotated;
    }

    void forceResync() {
        needFullRedraw = true;
    }

private:
    struct LcdOp {
        byte data;
        uint8_t mode;
        uint32_t postDelayUs;
    };

    enum FsmState {
        FSM_IDLE,
        FSM_LOAD_OP,
        FSM_HIGH_HOLD,
        FSM_LOW_SETUP,
        FSM_LOW_HOLD
    };

    gpio_num_t PIN_RS;
    gpio_num_t PIN_E;
    gpio_num_t PIN_D4;
    gpio_num_t PIN_D5;
    gpio_num_t PIN_D6;
    gpio_num_t PIN_D7;

    TaskHandle_t taskHandle;
    esp_timer_handle_t hwTimer;
    bool lastRotated;
    volatile bool needFullRedraw;
    portMUX_TYPE bufMux;
    portMUX_TYPE fsmMux;

    LcdOp opQueue[256];
    volatile uint8_t qHead;
    volatile uint8_t qTail;
    FsmState fsmState;
    LcdOp currentOp;

    bool overrideEnabled[256];
    byte overrideBitmaps[256][8];
    uint16_t cgramSlotTag[8];
    byte lastHwFrame[LCD_ROWS][LCD_COLS];

    static byte flipBits5(byte b) {
        byte res = 0;
        if (b & 0b00001) res |= 0b10000;
        if (b & 0b00010) res |= 0b01000;
        if (b & 0b00100) res |= 0b00100;
        if (b & 0b01000) res |= 0b00010;
        if (b & 0b10000) res |= 0b00001;
        return res;
    }

    static void rotateGlyph180(const byte src[8], byte dst[8]) {
        for (int i = 0; i < 8; ++i) {
            dst[i] = flipBits5(src[7 - i]);
        }
    }

    void setDataPins(byte nibble) {
        gpio_set_level(PIN_D4, (nibble >> 0) & 0b1);
        gpio_set_level(PIN_D5, (nibble >> 1) & 0b1);
        gpio_set_level(PIN_D6, (nibble >> 2) & 0b1);
        gpio_set_level(PIN_D7, (nibble >> 3) & 0b1);
    }

    uint8_t queueFree() const {
        return 255 - (uint8_t)(qHead - qTail);
    }

    void pushOp(byte data, uint8_t mode, uint32_t postDelayUs) {
        if (queueFree() == 0) return;
        opQueue[qHead] = {data, mode, postDelayUs};
        __asm__ __volatile__("" ::: "memory");
        qHead = (uint8_t)(qHead + 1);

        bool needStart = false;
        taskENTER_CRITICAL(&fsmMux);
        if (fsmState == FSM_IDLE) {
            fsmState = FSM_LOAD_OP;
            needStart = true;
        }
        taskEXIT_CRITICAL(&fsmMux);

        if (needStart && hwTimer != nullptr) {
            esp_timer_start_once(hwTimer, 1);
        }
    }

    void enqueueCmd(byte cmd) {
        uint32_t delayUs = (cmd == 0x01 || cmd == 0x02) ? 3000 : 60;
        pushOp(cmd, 0, delayUs);
    }

    void enqueueData(byte data) {
        pushOp(data, 1, 60);
    }

    void enqueueInit() {
        pushOp(0x00, 3, 50000);
        pushOp(0x03, 2, 5000);
        pushOp(0x03, 2, 5000);
        pushOp(0x03, 2, 500);
        pushOp(0x02, 2, 500);
        enqueueCmd(0x28);
        enqueueCmd(0x08);
        enqueueCmd(0x01);
        enqueueCmd(0x06);
        enqueueCmd(0x0C);
    }

    void enqueueCgram(int slot, const byte glyph[8]) {
        enqueueCmd(0x40 | ((slot & 0x07) << 3));
        for (int i = 0; i < 8; ++i) {
            enqueueData(glyph[i] & 0b00011111);
        }
    }

    void enqueueCursor(int col, int row) {
        static constexpr byte ROW_OFFSETS[2] = {0x00, 0x40};
        enqueueCmd(0x80 | (col + ROW_OFFSETS[row]));
    }

    void onTimer() {
        switch (fsmState) {
            case FSM_LOAD_OP: {
                bool empty = false;
                taskENTER_CRITICAL(&fsmMux);
                if (qHead == qTail) {
                    fsmState = FSM_IDLE;
                    empty = true;
                } else {
                    currentOp = opQueue[qTail];
                }
                taskEXIT_CRITICAL(&fsmMux);

                if (empty) return;

                if (currentOp.mode == 3) {
                    taskENTER_CRITICAL(&fsmMux);
                    qTail = (uint8_t)(qTail + 1);
                    fsmState = FSM_LOAD_OP;
                    taskEXIT_CRITICAL(&fsmMux);
                    esp_timer_start_once(hwTimer, currentOp.postDelayUs);
                    return;
                }

                if (currentOp.mode == 2) {
                    gpio_set_level(PIN_RS, 0);
                    setDataPins(currentOp.data & 0b00001111);
                    gpio_set_level(PIN_E, 1);
                    taskENTER_CRITICAL(&fsmMux);
                    fsmState = FSM_LOW_HOLD;
                    taskEXIT_CRITICAL(&fsmMux);
                    esp_timer_start_once(hwTimer, 20);
                    return;
                }

                gpio_set_level(PIN_RS, currentOp.mode);
                setDataPins((currentOp.data >> 4) & 0b00001111);
                gpio_set_level(PIN_E, 1);
                taskENTER_CRITICAL(&fsmMux);
                fsmState = FSM_HIGH_HOLD;
                taskEXIT_CRITICAL(&fsmMux);
                esp_timer_start_once(hwTimer, 20);
                break;
            }

            case FSM_HIGH_HOLD: {
                gpio_set_level(PIN_E, 0);
                taskENTER_CRITICAL(&fsmMux);
                fsmState = FSM_LOW_SETUP;
                taskEXIT_CRITICAL(&fsmMux);
                esp_timer_start_once(hwTimer, 50);
                break;
            }

            case FSM_LOW_SETUP: {
                setDataPins(currentOp.data & 0b00001111);
                gpio_set_level(PIN_E, 1);
                taskENTER_CRITICAL(&fsmMux);
                fsmState = FSM_LOW_HOLD;
                taskEXIT_CRITICAL(&fsmMux);
                esp_timer_start_once(hwTimer, 20);
                break;
            }

            case FSM_LOW_HOLD: {
                gpio_set_level(PIN_E, 0);
                uint32_t waitUs = currentOp.postDelayUs;
                taskENTER_CRITICAL(&fsmMux);
                qTail = (uint8_t)(qTail + 1);
                fsmState = FSM_LOAD_OP;
                taskEXIT_CRITICAL(&fsmMux);
                esp_timer_start_once(hwTimer, waitUs > 0 ? waitUs : 1);
                break;
            }

            case FSM_IDLE:
                break;
        }
    }

    void renderFrame() {
        if (queueFree() < 140) return;

        bool isRot = rotated;
        if (isRot != lastRotated || needFullRedraw) {
            lastRotated = isRot;
            needFullRedraw = false;
            enqueueInit();
            for (int i = 0; i < 8; ++i) {
                cgramSlotTag[i] = 0xFFFF;
            }
            memset(lastHwFrame, 0xFF, sizeof(lastHwFrame));
        }

        byte snap[LCD_ROWS][LCD_COLS];
        bool ovEn[256];
        byte ovBmp[256][8];

        taskENTER_CRITICAL(&bufMux);
        memcpy(snap, SCREEN_BUFFER, sizeof(snap));
        memcpy(ovEn, overrideEnabled, sizeof(ovEn));
        memcpy(ovBmp, overrideBitmaps, sizeof(ovBmp));
        taskEXIT_CRITICAL(&bufMux);

        uint16_t neededTags[8];
        int neededCount = 0;

        for (int r = 0; r < LCD_ROWS; ++r) {
            for (int c = 0; c < LCD_COLS; ++c) {
                byte ch = snap[r][c];
                if (!ovEn[ch]) continue;

                uint16_t tag = (uint16_t)ch | 0x0100 | (isRot ? 0x0200 : 0);
                bool exists = false;
                for (int k = 0; k < neededCount; ++k) {
                    if (neededTags[k] == tag) {
                        exists = true;
                        break;
                    }
                }
                if (!exists && neededCount < 8) {
                    neededTags[neededCount++] = tag;
                }
            }
        }

        bool slotUsed[8] = {false, false, false, false, false, false, false, false};
        for (int k = 0; k < neededCount; ++k) {
            for (int s = 0; s < 8; ++s) {
                if (cgramSlotTag[s] == neededTags[k]) {
                    slotUsed[s] = true;
                    break;
                }
            }
        }

        for (int k = 0; k < neededCount; ++k) {
            uint16_t tag = neededTags[k];
            int foundSlot = -1;
            for (int s = 0; s < 8; ++s) {
                if (cgramSlotTag[s] == tag) {
                    foundSlot = s;
                    break;
                }
            }
            if (foundSlot == -1) {
                for (int s = 0; s < 8; ++s) {
                    if (!slotUsed[s]) {
                        foundSlot = s;
                        slotUsed[s] = true;
                        cgramSlotTag[s] = tag;

                        byte ch = (byte)(tag & 0xFF);
                        if (isRot) {
                            byte rotGlyph[8];
                            rotateGlyph180(ovBmp[ch], rotGlyph);
                            enqueueCgram(foundSlot, rotGlyph);
                        } else {
                            enqueueCgram(foundSlot, ovBmp[ch]);
                        }
                        break;
                    }
                }
            }
        }

        byte targetHwFrame[LCD_ROWS][LCD_COLS];
        for (int r = 0; r < LCD_ROWS; ++r) {
            for (int c = 0; c < LCD_COLS; ++c) {
                int hwR = isRot ? (LCD_ROWS - 1 - r) : r;
                int hwC = isRot ? (LCD_COLS - 1 - c) : c;
                byte ch = snap[r][c];

                byte outByte = ch;
                if (ovEn[ch]) {
                    uint16_t tag = (uint16_t)ch | 0x0100 | (isRot ? 0x0200 : 0);
                    for (int s = 0; s < 8; ++s) {
                        if (cgramSlotTag[s] == tag) {
                            outByte = (byte)s;
                            break;
                        }
                    }
                }
                targetHwFrame[hwR][hwC] = outByte;
            }
        }

        for (int r = 0; r < LCD_ROWS; ++r) {
            bool rowChanged = false;
            for (int c = 0; c < LCD_COLS; ++c) {
                if (targetHwFrame[r][c] != lastHwFrame[r][c]) {
                    rowChanged = true;
                    break;
                }
            }
            if (rowChanged) {
                enqueueCursor(0, r);
                for (int c = 0; c < LCD_COLS; ++c) {
                    enqueueData(targetHwFrame[r][c]);
                    lastHwFrame[r][c] = targetHwFrame[r][c];
                }
            }
        }
    }

    static void timerTrampoline(void* arg) {
        static_cast<LcdDisplay*>(arg)->onTimer();
    }

    static void taskTrampoline(void* param) {
        LcdDisplay* self = static_cast<LcdDisplay*>(param);
        while (true) {
            self->renderFrame();
            vTaskDelay(pdMS_TO_TICKS(30));
        }
    }
};