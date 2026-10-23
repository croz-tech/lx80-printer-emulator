// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
#include "parallel_port.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <rom/ets_sys.h>
#include <soc/gpio_struct.h>

#include "config.h"

namespace parport {

static constexpr uint32_t RING = RX_BUFFER_SIZE;  // entries, power of two
static_assert((RING & (RING - 1)) == 0, "RX_BUFFER_SIZE must be a power of two");
static constexpr uint32_t RESUME_FREE = 1024;     // free entries before BUSY is released
static constexpr uint32_t HOLD_FREE = 64;         // keep BUSY high below this

static DRAM_ATTR uint16_t ring[RING];
static volatile DRAM_ATTR uint32_t head = 0;  // written by producers
static volatile DRAM_ATTR uint32_t tail = 0;  // written by the consumer
static volatile DRAM_ATTR bool holding = false;
static volatile DRAM_ATTR bool paperIsOut = false;
static DRAM_ATTR bool latched = false;  // BUSY flip-flop + data latch in hardware
static volatile DRAM_ATTR uint32_t received = 0;
static DRAM_ATTR portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

static DRAM_ATTR const uint8_t dataPins[8] = {PIN_D0, PIN_D1, PIN_D2, PIN_D3,
                                              PIN_D4, PIN_D5, PIN_D6, PIN_D7};

#define OUT_HIGH(pin) (GPIO.out_w1ts = (1u << (pin)))
#define OUT_LOW(pin) (GPIO.out_w1tc = (1u << (pin)))

static inline uint32_t IRAM_ATTR freeSpace() { return RING - 1 - (head - tail); }

static inline bool IRAM_ATTR strobeLow() { return !((GPIO.in >> PIN_STROBE) & 1); }

static inline void IRAM_ATTR ackAndRelease() {
    OUT_LOW(PIN_ACK);
    ets_delay_us(ACK_PULSE_US);
    OUT_HIGH(PIN_ACK);
    if (!latched) {
        OUT_LOW(PIN_BUSY);
        return;
    }
    // /STROBE low holds the flip-flop's /PRE, which would win over /CLR and
    // leave BUSY set with no further edge to report it, so let it end first.
    for (int i = 0; i < 100 && strobeLow(); i++) ets_delay_us(1);
    OUT_LOW(PIN_BUSY);  // pulse /CLR: BUSY low, data latch transparent again
    ets_delay_us(1);
    OUT_HIGH(PIN_BUSY);
}

static void IRAM_ATTR strobeIsr(void*) {
    // Sample the data lines first, before anything else can change. With the
    // latched front end the hardware has already raised BUSY and held the data.
    uint32_t in0 = GPIO.in;
    uint32_t in1 = GPIO.in1.data;
    if (!latched) OUT_HIGH(PIN_BUSY);

    uint8_t b = 0;
    for (int i = 0; i < 8; i++) {
        int pin = dataPins[i];
        uint32_t level = pin < 32 ? (in0 >> pin) & 1 : (in1 >> (pin - 32)) & 1;
        b |= level << i;
    }

    bool release;
    portENTER_CRITICAL_ISR(&mux);
    if (freeSpace() > 0) {
        ring[head & (RING - 1)] = b;
        head = head + 1;
        received = received + 1;
    }
    release = freeSpace() > HOLD_FREE && !paperIsOut;
    if (!release) holding = true;
    portEXIT_CRITICAL_ISR(&mux);

    if (release) ackAndRelease();
}

static void IRAM_ATTR initIsr(void*) {
    portENTER_CRITICAL_ISR(&mux);
    if (freeSpace() > 0) {
        ring[head & (RING - 1)] = INIT_MARKER;
        head = head + 1;
    }
    portEXIT_CRITICAL_ISR(&mux);
}

void begin(bool latchedFrontEnd) {
    latched = latchedFrontEnd;
    for (int i = 0; i < 8; i++) pinMode(dataPins[i], INPUT);
    pinMode(PIN_STROBE, INPUT_PULLUP);
    pinMode(PIN_INIT, INPUT_PULLUP);
    pinMode(PIN_AUTOFEED, INPUT_PULLUP);

    pinMode(PIN_BUSY, OUTPUT);
    pinMode(PIN_ACK, OUTPUT);
    pinMode(PIN_PE, OUTPUT);
    pinMode(PIN_SELECT, OUTPUT);
    pinMode(PIN_ERROR, OUTPUT);
    digitalWrite(PIN_ACK, HIGH);
    digitalWrite(PIN_PE, LOW);
    digitalWrite(PIN_SELECT, HIGH);
    digitalWrite(PIN_ERROR, HIGH);
    digitalWrite(PIN_BUSY, latched ? HIGH : LOW);  // latched: /CLR idles high

    // IRAM-safe handlers keep the handshake alive while flash is being written.
    gpio_install_isr_service(ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3);
    gpio_set_intr_type((gpio_num_t)PIN_STROBE, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add((gpio_num_t)PIN_STROBE, strobeIsr, nullptr);
    gpio_set_intr_type((gpio_num_t)PIN_INIT, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add((gpio_num_t)PIN_INIT, initIsr, nullptr);
    gpio_intr_enable((gpio_num_t)PIN_STROBE);
    gpio_intr_enable((gpio_num_t)PIN_INIT);

    if (latched) {
        // The flip-flop powers up in either state; start with BUSY low.
        OUT_LOW(PIN_BUSY);
        ets_delay_us(1);
        OUT_HIGH(PIN_BUSY);
    }
    Serial.printf("Parallel port: %s front end\n", latched ? "latched" : "direct");
}

int read(uint16_t* out, int max) {
    int n = 0;
    uint32_t h = head;
    while (n < max && tail != h) {
        out[n++] = ring[tail & (RING - 1)];
        tail = tail + 1;
    }
    return n;
}

void service() {
    if (!holding || paperIsOut) return;
    bool release = false;
    portENTER_CRITICAL(&mux);
    if (holding && freeSpace() >= RESUME_FREE) {
        holding = false;
        release = true;
    }
    portEXIT_CRITICAL(&mux);
    if (release) ackAndRelease();
}

void inject(const uint8_t* data, size_t len) {
    while (len > 0) {
        size_t n = 0;
        portENTER_CRITICAL(&mux);
        while (n < len && freeSpace() > HOLD_FREE * 2) {
            ring[head & (RING - 1)] = data[n++];
            head = head + 1;
        }
        portEXIT_CRITICAL(&mux);
        data += n;
        len -= n;
        if (len) delay(5);
    }
}

void setPaperOut(bool out) {
    if (out == paperIsOut) return;
    paperIsOut = out;
    if (out) {
        if (!latched) OUT_HIGH(PIN_BUSY);  // latched: BUSY stays set after the next byte
        OUT_HIGH(PIN_PE);
        OUT_LOW(PIN_ERROR);
        OUT_LOW(PIN_SELECT);
    } else {
        OUT_LOW(PIN_PE);
        OUT_HIGH(PIN_ERROR);
        OUT_HIGH(PIN_SELECT);
        // A byte that arrived while out of paper is acknowledged by service();
        // otherwise just drop BUSY.
        if (holding) service();
        else if (!latched) OUT_LOW(PIN_BUSY);
    }
}

bool paperOut() { return paperIsOut; }
bool autoFeedAsserted() { return digitalRead(PIN_AUTOFEED) == LOW; }
uint32_t bytesReceived() { return received; }
size_t buffered() { return head - tail; }

}  // namespace parport
