#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <switch.h>

#define FB_WIDTH  1280
#define FB_HEIGHT 720

#define WHITE_COUNT 7
#define BLACK_COUNT 5

// Цвета в формате RGBA8888 (Little Endian: 0xAABBGGRR)
#define COL_BG          0xFF1A1A1A
#define COL_WHITE       0xFFF5F5F5
#define COL_WHITE_PRESS 0xFF77DD77
#define COL_BLACK       0xFF181818
#define COL_BLACK_PRESS 0xFFFF9944

typedef struct {
    int x, y, w, h;
    float freq;
    bool pressed;
} Key;

static void fillRect(u32* fb, u32 stride_pixels, int x, int y, int w, int h, u32 color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > FB_WIDTH)  w = FB_WIDTH - x;
    if (y + h > FB_HEIGHT) h = FB_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    for (int row = y; row < y + h; row++) {
        u32* line = fb + row * stride_pixels + x;
        for (int col = 0; col < w; col++) {
            line[col] = color;
        }
    }
}

int main(int argc, char* argv[]) {
    // Настройка управления и сенсорного экрана
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();

    // Инициализация вибромоторов (HD Rumble) для левого и правого Joy-Con
    HidVibrationDeviceHandle vibrationDevices[2][2];
    hidInitializeVibrationDevices(vibrationDevices[0], 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    hidInitializeVibrationDevices(vibrationDevices[1], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);

    HidVibrationValue vibStop = {
        .amp_low = 0.0f, .freq_low = 160.0f,
        .amp_high = 0.0f, .freq_high = 320.0f
    };

    // Инициализация фреймбуфера 1280x720
    NWindow* win = nwindowGetDefault();
    Framebuffer fb;
    framebufferCreate(&fb, win, FB_WIDTH, FB_HEIGHT, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&fb);

    // 7 белых клавиш (C4, D4, E4, F4, G4, A4, B4) -> Правый Joy-Con
    const float whiteFreqs[WHITE_COUNT] = {
        261.63f, // До
        293.66f, // Ре
        329.63f, // Ми
        349.23f, // Фа
        392.00f, // Соль
        440.00f, // Ля
        493.88f  // Си
    };

    Key whiteKeys[WHITE_COUNT];
    int gap = 4;
    int totalWhiteW = FB_WIDTH - gap * (WHITE_COUNT + 1);
    int whiteW = totalWhiteW / WHITE_COUNT;
    int whiteH = FB_HEIGHT - gap * 2;

    for (int i = 0; i < WHITE_COUNT; i++) {
        whiteKeys[i].x = gap + i * (whiteW + gap);
        whiteKeys[i].y = gap;
        whiteKeys[i].w = whiteW;
        whiteKeys[i].h = whiteH;
        whiteKeys[i].freq = whiteFreqs[i];
        whiteKeys[i].pressed = false;
    }

    // 5 черных клавиш (C#4, D#4, F#4, G#4, A#4) -> Левый Joy-Con
    // Позиции стыков между белыми: 0-1, 1-2, (пропуск 2-3), 3-4, 4-5, 5-6
    const int blackSlots[BLACK_COUNT] = { 0, 1, 3, 4, 5 };
    const float blackFreqs[BLACK_COUNT] = {
        277.18f, // До#
        311.13f, // Ре#
        369.99f, // Фа#
        415.30f, // Соль#
        466.16f  // Ля#
    };

    Key blackKeys[BLACK_COUNT];
    int blackW = (int)(whiteW * 0.62f);
    int blackH = (int)(FB_HEIGHT * 0.56f);

    for (int i = 0; i < BLACK_COUNT; i++) {
        int slot = blackSlots[i];
        int boundaryX = whiteKeys[slot].x + whiteKeys[slot].w + gap / 2;
        blackKeys[i].x = boundaryX - blackW / 2;
        blackKeys[i].y = gap;
        blackKeys[i].w = blackW;
        blackKeys[i].h = blackH;
        blackKeys[i].freq = blackFreqs[i];
        blackKeys[i].pressed = false;
    }

    HidTouchScreenState touchState = {0};

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;

        // Сброс состояний клавиш на текущий кадр
        for (int i = 0; i < WHITE_COUNT; i++) whiteKeys[i].pressed = false;
        for (int i = 0; i < BLACK_COUNT; i++) blackKeys[i].pressed = false;

        float rightFreq = 0.0f; // Для белых клавиш
        float leftFreq  = 0.0f; // Для черных клавиш

        // Опрос мультитача
        if (hidGetTouchScreenStates(&touchState, 1)) {
            for (s32 t = 0; t < touchState.count; t++) {
                int tx = touchState.touches[t].x;
                int ty = touchState.touches[t].y;
                bool hitBlack = false;

                // 1. Сначала проверяем верхние черные клавиши (левый Joy-Con)
                for (int i = 0; i < BLACK_COUNT; i++) {
                    if (tx >= blackKeys[i].x && tx < blackKeys[i].x + blackKeys[i].w &&
                        ty >= blackKeys[i].y && ty < blackKeys[i].y + blackKeys[i].h) {
                        blackKeys[i].pressed = true;
                        leftFreq = blackKeys[i].freq;
                        hitBlack = true;
                        break;
                    }
                }

                // 2. Если не попали в черную — проверяем белые (правый Joy-Con)
                if (!hitBlack) {
                    for (int i = 0; i < WHITE_COUNT; i++) {
                        if (tx >= whiteKeys[i].x && tx < whiteKeys[i].x + whiteKeys[i].w &&
                            ty >= whiteKeys[i].y && ty < whiteKeys[i].y + whiteKeys[i].h) {
                            whiteKeys[i].pressed = true;
                            rightFreq = whiteKeys[i].freq;
                            break;
                        }
                    }
                }
            }
        }

        // Формируем вибросигналы: [0] = левый Joy-Con, [1] = правый Joy-Con
        HidVibrationValue vibs[2] = { vibStop, vibStop };

        if (leftFreq > 0.0f) {
            vibs[0].amp_high  = 0.85f;
            vibs[0].freq_high = leftFreq;
            vibs[0].amp_low   = 0.25f;
            vibs[0].freq_low  = leftFreq * 0.5f;
        }

        if (rightFreq > 0.0f) {
            vibs[1].amp_high  = 0.85f;
            vibs[1].freq_high = rightFreq;
            vibs[1].amp_low   = 0.25f;
            vibs[1].freq_low  = rightFreq * 0.5f;
        }

        // Отправляем вибрацию в оба режима (Handheld и отсоединенные Joy-Con)
        hidSendVibrationValues(vibrationDevices[0], vibs, 2);
        hidSendVibrationValues(vibrationDevices[1], vibs, 2);

        // Отрисовка
        u32 stride;
        u32* framebuf = (u32*)framebufferBegin(&fb, &stride);
        u32 stride_pixels = stride / sizeof(u32);

        fillRect(framebuf, stride_pixels, 0, 0, FB_WIDTH, FB_HEIGHT, COL_BG);

        for (int i = 0; i < WHITE_COUNT; i++) {
            u32 col = whiteKeys[i].pressed ? COL_WHITE_PRESS : COL_WHITE;
            fillRect(framebuf, stride_pixels, whiteKeys[i].x, whiteKeys[i].y, whiteKeys[i].w, whiteKeys[i].h, col);
        }

        for (int i = 0; i < BLACK_COUNT; i++) {
            u32 col = blackKeys[i].pressed ? COL_BLACK_PRESS : COL_BLACK;
            fillRect(framebuf, stride_pixels, blackKeys[i].x, blackKeys[i].y, blackKeys[i].w, blackKeys[i].h, col);
        }

        framebufferEnd(&fb);
    }

    // Остановка вибрации перед выходом
    HidVibrationValue stopAll[2] = { vibStop, vibStop };
    hidSendVibrationValues(vibrationDevices[0], stopAll, 2);
    hidSendVibrationValues(vibrationDevices[1], stopAll, 2);

    framebufferClose(&fb);
    return 0;
}
