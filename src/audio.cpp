// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "audio.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <freertos/queue.h>
#include <math.h>

#include "config.h"

namespace audio {

static constexpr int RATE = 16000;
static constexpr int BLOCK = 256;
static constexpr int QUEUE_LEN = 512;
static constexpr float TWO_PI_F = 6.2831853f;

// Head and paper speeds (1/240 inch or 1/216 inch per second).
static constexpr float SPEED_UNITS[3] = {
    2400.0f,  // draft: 10 in/s = 100 cps pica
    1200.0f,  // half speed / emphasized
    768.0f,   // NLQ pass
};
static constexpr float SLEW_UNITS = 3600.0f;
static constexpr float FEED_ROWS = 360.0f;  // ~100 ms per 1/6 inch line (manual H-1)
static constexpr int BEEP_SAMPLES = RATE / 8;

// sinf() costs several hundred cycles, so the oscillators use 32-bit phase
// accumulators into a 256-entry table instead.
static constexpr int SINE_BITS = 8;
static float* sineTable;
static constexpr uint32_t phaseStep(float hz) { return (uint32_t)(hz / RATE * 4294967296.0); }
static inline float sine(uint32_t phase) { return sineTable[phase >> (32 - SINE_BITS)]; }

static QueueHandle_t queue;
static volatile bool soundOn = false;
static volatile bool realtimeOn = false;
static volatile float gain = 0.6f;

class QueueSink : public MechSink {
public:
    void push(const MechEvent& e) override {
        if (!soundOn && !realtimeOn) return;
        // Real-time mode blocks here, which back-pressures the parallel port.
        xQueueSend(queue, &e, realtimeOn ? portMAX_DELAY : 0);
    }
};
static QueueSink queueSink;

class Synth {
public:
    bool active = false;

    void reset() {
        active = false;
        clickEnv = motorEnv = paperEnv = 0;
        beepLeft = 0;
    }

    bool quiet() const {
        return !active && clickEnv < 0.001f && motorEnv < 0.001f && paperEnv < 0.001f && beepLeft == 0;
    }

    void start(const MechEvent& e) {
        ev = e;
        active = true;
        travelled = 0;
        colsDone = 0;
        switch (e.type) {
            case MECH_MOVE:
                length = fabsf((float)e.x1 - headX);
                step = SLEW_UNITS / RATE;
                target = e.x1;
                break;
            case MECH_FIRE:
                headX = e.x0;
                length = fabsf((float)e.x1 - (float)e.x0);
                step = SPEED_UNITS[e.speed < 3 ? e.speed : 0] / RATE;
                target = e.x1;
                dotsPerCol = e.ncols ? (float)e.dots / e.ncols : 0;
                break;
            case MECH_FEED:
                length = e.x1;
                step = FEED_ROWS / RATE;
                break;
            case MECH_BEEP:
                beepLeft = BEEP_SAMPLES;
                active = false;
                break;
            default:
                active = false;
                break;
        }
        if (active && length <= 0) {
            if (ev.type != MECH_FEED) headX = target;
            active = false;
        }
    }

    float sample() {
        if (active) advance();

        float noise = (float)(int32_t)(rng = rng * 1664525u + 1013904223u) / 2147483648.0f;
        float s = clickEnv * (0.55f * noise + 0.6f * sine(ph1)) + motorEnv * sine(ph2) +
                  paperEnv * (0.7f * sine(ph3) + 0.3f * noise);
        if (beepLeft > 0) {
            beepLeft--;
            s += 0.35f * (beepPh < 0.5f ? 1.0f : -1.0f);
            beepPh += 2200.0f / RATE;
            if (beepPh >= 1.0f) beepPh -= 1.0f;
        }
        ph1 += phaseStep(3100.0f);
        ph2 += phaseStep(1150.0f);
        ph3 += phaseStep(420.0f);
        clickEnv *= 0.88f;
        motorEnv *= 0.93f;
        paperEnv *= 0.97f;
        return s;
    }

private:
    void advance() {
        travelled += step;
        if (ev.type == MECH_FEED) {
            rowAcc += step;
            while (rowAcc >= 1.0f) {
                paperEnv = 0.4f;
                rowAcc -= 1.0f;
            }
        } else {
            // carriage stepper: one step per 1/120 inch
            stepAcc += step;
            while (stepAcc >= 2.0f) {
                motorEnv = 0.22f;
                stepAcc -= 2.0f;
            }
            if (ev.type == MECH_FIRE && ev.ncols) {
                while (colsDone < ev.ncols && travelled >= (colsDone + 0.5f) * length / ev.ncols) {
                    float strength = dotsPerCol / 7.0f;
                    clickEnv = 0.35f + 0.65f * (strength > 1 ? 1 : strength);
                    colsDone++;
                }
            }
        }
        if (travelled >= length) {
            if (ev.type != MECH_FEED) headX = target;
            active = false;
        }
    }

    MechEvent ev{};
    float headX = 0, target = 0, length = 0, step = 0, travelled = 0;
    float stepAcc = 0, rowAcc = 0, dotsPerCol = 0;
    int colsDone = 0;
    float clickEnv = 0, motorEnv = 0, paperEnv = 0;
    uint32_t ph1 = 0, ph2 = 0, ph3 = 0;
    float beepPh = 0;
    int beepLeft = 0;
    uint32_t rng = 12345;
};

static Synth synth;
static volatile bool synthBusy = false;

static void audioTask(void*) {
    static uint16_t frames[BLOCK * 2];
    bool i2sRunning = false;
    int idleBlocks = 0;

    auto stopI2s = [&]() {
        if (!i2sRunning) return;
        i2s_zero_dma_buffer(I2S_NUM_0);
        i2s_stop(I2S_NUM_0);
        i2sRunning = false;
    };

    for (;;) {
        if (!soundOn && !realtimeOn) {
            xQueueReset(queue);
            synth.reset();
            synthBusy = false;
            stopI2s();
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (synth.quiet() && uxQueueMessagesWaiting(queue) == 0) {
            synthBusy = false;
            MechEvent e;
            if (xQueuePeek(queue, &e, pdMS_TO_TICKS(50)) != pdTRUE) {
                if (++idleBlocks > 20) stopI2s();
                continue;
            }
        }
        idleBlocks = 0;
        synthBusy = true;

        float g = gain;
        bool out = soundOn;
        for (int i = 0; i < BLOCK; i++) {
            if (!synth.active) {
                MechEvent e;
                if (xQueueReceive(queue, &e, 0) == pdTRUE) synth.start(e);
            }
            float s = synth.sample() * g;
            if (s > 1.0f) s = 1.0f;
            if (s < -1.0f) s = -1.0f;
            uint16_t v = out ? (uint16_t)((uint8_t)(128 + s * 127.0f)) << 8 : 0x8000;
            frames[2 * i] = v;
            frames[2 * i + 1] = v;
        }

        if (out) {
            if (!i2sRunning) {
                i2s_start(I2S_NUM_0);
                i2sRunning = true;
            }
            size_t written;
            i2s_write(I2S_NUM_0, frames, sizeof(frames), &written, portMAX_DELAY);
            // i2s_write() returns at once while DMA buffers are free (e.g. after a
            // flash write stalled this core), so yield a tick per 16 ms block to keep
            // core 0's idle task, and with it the task watchdog, fed.
            vTaskDelay(1);
        } else {
            stopI2s();
            vTaskDelay(pdMS_TO_TICKS(BLOCK * 1000 / RATE));  // keep real-time pacing
        }
    }
}

void begin() {
    queue = xQueueCreate(QUEUE_LEN, sizeof(MechEvent));
    sineTable = (float*)malloc(sizeof(float) << SINE_BITS);
    for (int i = 0; i < (1 << SINE_BITS); i++) sineTable[i] = sinf(TWO_PI_F * i / (1 << SINE_BITS));

    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_DAC_BUILT_IN);
    cfg.sample_rate = RATE;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_MSB;
    cfg.intr_alloc_flags = 0;
    cfg.dma_buf_count = 4;
    cfg.dma_buf_len = BLOCK;
    // With the default PLL_D2 clock the divider cannot reach 16 kHz in DAC mode
    // and the driver silently runs about 5.5x fast (measured); the APLL is exact.
    cfg.use_apll = true;
    i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
    i2s_set_pin(I2S_NUM_0, nullptr);
#if PIN_AUDIO == 25
    i2s_set_dac_mode(I2S_DAC_CHANNEL_RIGHT_EN);
#elif PIN_AUDIO == 26
    i2s_set_dac_mode(I2S_DAC_CHANNEL_LEFT_EN);
#else
#error "PIN_AUDIO must be a DAC pin (25 or 26)"
#endif
    i2s_zero_dma_buffer(I2S_NUM_0);
    i2s_stop(I2S_NUM_0);

    xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 2, nullptr, 0);
}

void configure(bool sound, uint8_t volume, bool realtime) {
    gain = (volume > 100 ? 100 : volume) / 100.0f;
    soundOn = sound;
    realtimeOn = sound && realtime;
}

MechSink* sink() { return &queueSink; }

bool busy() { return synthBusy; }

}  // namespace audio
