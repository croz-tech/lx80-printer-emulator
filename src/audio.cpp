// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Printer sound.
//
// The emulator does not produce sound itself. Each time the real printer would
// move, it reports a "mechanical event" (src/core/sinks.h): the carriage moving
// without printing, the head printing a stretch of a line, a paper feed, or
// the beeper. Those events are queued here and played back by a synthesiser
// task on core 0, which works out sample by sample where the head is, when
// the carriage stepper motor steps, when each column of pins fires and when
// the paper-feed motor turns, and mixes the corresponding noises.
//
// The samples go out as 16-bit I2S digital audio to a MAX98357 module, which
// converts them and drives the speaker itself. The ESP32's I2S peripheral and
// its DMA send them at exactly RATE samples per second without CPU
// involvement. (The ESP32's built-in 8-bit DAC was used at first, but its
// analogue output picks up the ESP32's supply noise, especially from Wi-Fi,
// which was audible even in silence.)
//
// Real-speed printing: because playback runs at true LX-80 speed, the queue
// empties no faster than a real printer would print. If the emulator is made
// to wait when the queue is full, the wait passes back through the printer
// task and the parallel-port buffer to the computer (BUSY), which is then
// paced exactly like a real LX-80.
#include "audio.h"

#include <Arduino.h>
#include <driver/i2s.h>
#include <freertos/queue.h>
#include <math.h>

#include "config.h"

namespace audio {

static constexpr int RATE = 16000;     // samples per second
static constexpr int BLOCK = 256;      // samples computed and sent per I2S write (16 ms)
static constexpr int QUEUE_LEN = 512;  // mechanical events waiting to be played
static constexpr float TWO_PI_F = 6.2831853f;

// How fast the head travels while printing, indexed by MechSpeed, in 1/240
// inch per second (the emulator's horizontal unit).
static constexpr float SPEED_UNITS[3] = {
    2400.0f,  // draft: 10 in/s = 100 characters per second at 10 cpi
    1200.0f,  // half speed: emphasized, double-density graphics
    768.0f,   // NLQ pass
};
static constexpr float SLEW_UNITS = 3600.0f;  // carriage moving without printing, 1/240 inch per second
static constexpr float FEED_ROWS = 360.0f;    // paper feed, 1/216 inch per second (~100 ms per 1/6 inch line, manual H-1)
static constexpr int BEEP_SAMPLES = RATE / 8; // beeper sounds for 1/8 s

// Sine oscillators. sinf() costs several hundred CPU cycles and three are
// needed per sample, so instead each oscillator keeps a 32-bit phase that
// wraps naturally once per cycle; its top SINE_BITS bits index a table of one
// sine cycle. phaseStep() is how far the phase moves per sample for a given
// frequency.
static constexpr int SINE_BITS = 8;
static float* sineTable;
static constexpr uint32_t phaseStep(float hz) { return (uint32_t)(hz / RATE * 4294967296.0); }
static inline float sine(uint32_t phase) { return sineTable[phase >> (32 - SINE_BITS)]; }

static QueueHandle_t queue;              // MechEvents from the printer task to the synthesiser
static volatile bool soundOn = false;    // set by configure()
static volatile bool realtimeOn = false; // pace printing (only while sound is on)
static volatile float gain = 0.0f;       // output scale, 0..1, set from the volume by configure()

// The volume setting is on a logarithmic (decibel) scale, because hearing is:
// each step of the 0-100 slider changes the level by the same number of
// decibels, so it sounds like the same change in loudness anywhere along the
// slider. 100 is full scale (0 dB), each step down is VOLUME_RANGE_DB / 100
// quieter, and 0 is silence. With a 40 dB range, 75 is -10 dB (gain 0.32),
// 50 is -20 dB (0.1) and 1 is -39.6 dB (0.0105). A wider range made the lower
// part of the slider too quiet to be useful.
static constexpr float VOLUME_RANGE_DB = 40.0f;

// Converts a 0-100 volume to a linear gain: dB = (volume - 100) * range / 100,
// gain = 10^(dB / 20). It runs only when the settings change, never per
// sample, so the exact powf() costs nothing worth approximating.
static float volumeToGain(uint8_t volume) {
    if (volume == 0) return 0.0f;
    if (volume > 100) volume = 100;
    float db = (volume - 100) * (VOLUME_RANGE_DB / 100.0f);
    return powf(10.0f, db / 20.0f);
}

// The emulator's MechSink. Runs in the printer task.
class QueueSink : public MechSink {
public:
    void push(const MechEvent& e) override {
        if (!soundOn && !realtimeOn) return;  // nobody is listening
        // In real-speed mode wait for room in the queue: this is where the
        // printer task (and so the computer) is slowed to printing speed.
        // Otherwise drop the event if the queue is full; the sound then skips
        // ahead but printing is not delayed.
        xQueueSend(queue, &e, realtimeOn ? portMAX_DELAY : 0);
    }
};
static QueueSink queueSink;

// The synthesiser. It plays one event at a time. Three decaying "envelopes"
// give the three kinds of noise; each is kicked up to a level when its
// mechanism acts and then dies away by a fixed factor every sample:
//   clickEnv  a pin column firing: a sharp click of noise plus a 3.1 kHz ring
//   motorEnv  a carriage stepper step: a short 1.15 kHz tone
//   paperEnv  a paper-feed step: a low 420 Hz rumble with some noise
class Synth {
public:
    bool active = false;  // an event is being played

    void reset() {
        active = false;
        clickEnv = motorEnv = paperEnv = 0;
        beepLeft = 0;
    }

    // True when nothing is playing and every sound has died away.
    bool quiet() const {
        return !active && clickEnv < 0.001f && motorEnv < 0.001f && paperEnv < 0.001f && beepLeft == 0;
    }

    // Begins playing an event: works out how far the mechanism will travel
    // (`length`) and how far it moves per sample (`step`).
    void start(const MechEvent& e) {
        ev = e;
        active = true;
        travelled = 0;
        colsDone = 0;
        switch (e.type) {
            case MECH_MOVE:  // carriage moves from where it is now to x1
                length = fabsf((float)e.x1 - headX);
                step = SLEW_UNITS / RATE;
                target = e.x1;
                break;
            case MECH_FIRE:  // head prints from x0 to x1
                headX = e.x0;
                length = fabsf((float)e.x1 - (float)e.x0);
                step = SPEED_UNITS[e.speed < 3 ? e.speed : 0] / RATE;
                target = e.x1;
                // Average pins fired per column, for the loudness of the clicks.
                dotsPerCol = e.ncols ? (float)e.dots / e.ncols : 0;
                break;
            case MECH_FEED:  // paper advances x1 rows
                length = e.x1;
                step = FEED_ROWS / RATE;
                break;
            case MECH_BEEP:  // a fixed-length tone; no travel
                beepLeft = BEEP_SAMPLES;
                active = false;
                break;
            default:
                active = false;
                break;
        }
        // Nothing to travel (e.g. a move to where the head already is).
        if (active && length <= 0) {
            if (ev.type != MECH_FEED) headX = target;
            active = false;
        }
    }

    // Computes the next sample, in the range about -1..1.
    float sample() {
        if (active) advance();

        // White noise from a linear congruential generator, scaled to -1..1.
        float noise = (float)(int32_t)(rng = rng * 1664525u + 1013904223u) / 2147483648.0f;
        float s = clickEnv * (0.55f * noise + 0.6f * sine(ph1)) + motorEnv * sine(ph2) +
                  paperEnv * (0.7f * sine(ph3) + 0.3f * noise);
        if (beepLeft > 0) {  // the beeper: a 2.2 kHz square wave
            beepLeft--;
            s += 0.35f * (beepPh < 0.5f ? 1.0f : -1.0f);
            beepPh += 2200.0f / RATE;
            if (beepPh >= 1.0f) beepPh -= 1.0f;
        }
        ph1 += phaseStep(3100.0f);
        ph2 += phaseStep(1150.0f);
        ph3 += phaseStep(420.0f);
        // Decay: each falls to 1% of its level in about 2 ms (click), 4 ms
        // (stepper) and 10 ms (paper feed).
        clickEnv *= 0.88f;
        motorEnv *= 0.93f;
        paperEnv *= 0.97f;
        return s;
    }

private:
    // Moves the current event on by one sample and triggers the sounds of
    // whatever happened during it.
    void advance() {
        travelled += step;
        if (ev.type == MECH_FEED) {
            // One rumble pulse per 1/216 inch of paper.
            rowAcc += step;
            while (rowAcc >= 1.0f) {
                paperEnv = 0.4f;
                rowAcc -= 1.0f;
            }
        } else {
            // The carriage stepper takes one step per 1/120 inch (2 units).
            stepAcc += step;
            while (stepAcc >= 2.0f) {
                motorEnv = 0.22f;
                stepAcc -= 2.0f;
            }
            // While printing, the `ncols` columns are spread evenly over the
            // travel. Each one clicks as the head passes the middle of it,
            // louder the more pins fire (up to all of them, taken as 7 on
            // average for solid text).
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

    MechEvent ev{};       // the event being played
    float headX = 0;      // where the head is, 1/240 inch (needed to time MECH_MOVE)
    float target = 0, length = 0, step = 0, travelled = 0;
    float stepAcc = 0, rowAcc = 0, dotsPerCol = 0;
    int colsDone = 0;
    float clickEnv = 0, motorEnv = 0, paperEnv = 0;
    uint32_t ph1 = 0, ph2 = 0, ph3 = 0;  // oscillator phases, see sine()
    float beepPh = 0;                    // beeper square-wave phase, 0..1
    int beepLeft = 0;                    // beeper samples still to play
    uint32_t rng = 12345;                // noise generator state
};

static Synth synth;
static volatile bool synthBusy = false;

// The synthesiser task, on core 0. Each pass computes BLOCK samples and hands
// them to the I2S driver, which waits while its DMA buffers are full; that
// wait is what keeps the task in step with the playback rate.
static void audioTask(void*) {
    // Stereo frames of signed 16-bit samples, left then right. Both channels
    // get the same value; a MAX98357 with its SD pin pulled high (as on the
    // usual breakout boards) plays the average of the two.
    static int16_t frames[BLOCK * 2];
    bool i2sRunning = false;
    int idleBlocks = 0;

    // Stops the I2S clocks and DMA while there is nothing to play. The DMA
    // buffers are filled with silence first, so that playback ends cleanly
    // rather than repeating the last block, and so that it starts with
    // silence next time. With no clocks the MAX98357 has nothing to play.
    auto stopI2s = [&]() {
        if (!i2sRunning) return;
        i2s_zero_dma_buffer(I2S_NUM_0);
        i2s_stop(I2S_NUM_0);
        i2sRunning = false;
    };

    for (;;) {
        // Sound switched off: drop anything queued and idle.
        if (!soundOn) {
            xQueueReset(queue);
            synth.reset();
            synthBusy = false;
            stopI2s();
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // Nothing playing: wait (up to 50 ms at a time) for an event. After
        // about a second of silence the I2S output is stopped.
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

        // Compute one block, taking the next event from the queue whenever the
        // previous one has finished.
        float g = gain;
        for (int i = 0; i < BLOCK; i++) {
            if (!synth.active) {
                MechEvent e;
                if (xQueueReceive(queue, &e, 0) == pdTRUE) synth.start(e);
            }
            float s = synth.sample() * g;
            if (s > 1.0f) s = 1.0f;
            if (s < -1.0f) s = -1.0f;
            // -1..1 to a signed 16-bit sample.
            int16_t v = (int16_t)(s * 32767.0f);
            frames[2 * i] = v;
            frames[2 * i + 1] = v;
        }

        if (!i2sRunning) {
            i2s_start(I2S_NUM_0);
            i2sRunning = true;
        }
        size_t written;
        i2s_write(I2S_NUM_0, frames, sizeof(frames), &written, portMAX_DELAY);
        // i2s_write() returns at once while DMA buffers are free (for example
        // after a flash write has stalled this core for a while), so this loop
        // could otherwise run for a long time without sleeping. Yielding one
        // tick per 16 ms block keeps core 0's idle task, and with it the task
        // watchdog, fed.
        vTaskDelay(1);
    }
}

void begin() {
    queue = xQueueCreate(QUEUE_LEN, sizeof(MechEvent));
    sineTable = (float*)malloc(sizeof(float) << SINE_BITS);
    for (int i = 0; i < (1 << SINE_BITS); i++) sineTable[i] = sinf(TWO_PI_F * i / (1 << SINE_BITS));

    // I2S0 as a standard (Philips) I2S transmitter, 16-bit stereo, as the
    // MAX98357 expects. It derives everything it needs from BCLK and LRCLK,
    // so no master clock (MCLK) pin is used. (Left at its default, the MCLK
    // pin would be GPIO0, the BOOT button.)
    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate = RATE;
    cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags = 0;
    cfg.dma_buf_count = 4;     // 4 x 16 ms of buffered sound
    cfg.dma_buf_len = BLOCK;
    // The audio PLL (APLL) gives exactly RATE; the default clock source only
    // approximates some rates.
    cfg.use_apll = true;
    i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);

    i2s_pin_config_t pins = {};
    pins.mck_io_num = I2S_PIN_NO_CHANGE;  // no MCLK
    pins.bck_io_num = PIN_I2S_BCLK;
    pins.ws_io_num = PIN_I2S_LRCLK;
    pins.data_out_num = PIN_I2S_DIN;
    pins.data_in_num = I2S_PIN_NO_CHANGE;  // transmit only
    i2s_set_pin(I2S_NUM_0, &pins);
    i2s_zero_dma_buffer(I2S_NUM_0);
    i2s_stop(I2S_NUM_0);  // started when there is something to play

    // Core 0, priority 2: below the Wi-Fi tasks, which must not be starved.
    xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 2, nullptr, 0);
}

void configure(bool sound, uint8_t volume, bool realtime) {
    gain = volumeToGain(volume);
    soundOn = sound;
    realtimeOn = sound && realtime;  // pacing needs the sound to be playing
}

MechSink* sink() { return &queueSink; }

bool busy() { return synthBusy; }

}  // namespace audio
