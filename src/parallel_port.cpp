// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Centronics parallel port, printer side. See parallel_port.h for the overall
// design and README.md for the circuit (U1 74LVC573 latch, U4 74HCT74 BUSY
// flip-flop).
#include "parallel_port.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <rom/ets_sys.h>
#include <soc/gpio_struct.h>

#include "config.h"

namespace parport {

// ---- Ring buffer --------------------------------------------------------------
//
// Bytes travel from the /STROBE interrupt (producer) to the printer task
// (consumer) through a ring buffer. `head` counts entries ever written and
// `tail` entries ever read; both only increase and wrap naturally at 2^32, so
// `head - tail` is always the number of entries waiting. The array index is
// the count masked to the buffer size, which is why the size must be a power
// of two.

static constexpr uint32_t RING = RX_BUFFER_SIZE;
static_assert((RING & (RING - 1)) == 0, "RX_BUFFER_SIZE must be a power of two");

// Flow control. Once fewer than HOLD_FREE entries are free, the byte that just
// arrived is stored but not acknowledged, so BUSY stays high. BUSY is released
// again only when RESUME_FREE entries are free. The gap between the two stops
// BUSY from flickering on and off for every byte while the buffer is nearly
// full, and leaves a margin for data injected from the web page.
static constexpr uint32_t RESUME_FREE = 1024;
static constexpr uint32_t HOLD_FREE = 64;

// Everything the interrupt handlers touch is placed in internal RAM
// (DRAM_ATTR) and the handlers in instruction RAM (IRAM_ATTR). While the flash
// chip is being written (saving a page image, say) the flash cache is
// switched off, and code or data left in flash could not be reached; these
// handlers keep the port working during those moments.
static DRAM_ATTR uint16_t ring[RING];
static volatile DRAM_ATTR uint32_t head = 0;  // written only by producers
static volatile DRAM_ATTR uint32_t tail = 0;  // written only by the consumer (read())
static volatile DRAM_ATTR uint32_t received = 0;

// BUSY is being held high because the buffer was too full to acknowledge the
// last byte; service() releases it once there is room.
static volatile DRAM_ATTR bool holding = false;

// The last byte has been stored and may be acknowledged, but /STROBE was still
// low, so clearing the flip-flop has to wait (see strobeEnded()). service()
// finishes the job once /STROBE goes high.
static volatile DRAM_ATTR bool releasePending = false;

static volatile DRAM_ATTR bool paperIsOut = false;

// Protects the ring buffer and the flags above. The ESP32 has two cores, so a
// plain interrupt disable is not enough; a spinlock critical section stops
// both the other core and interrupts on this core from interleaving.
static DRAM_ATTR portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// ---- Handshake statistics (see Stats in parallel_port.h) ---------------------

static volatile DRAM_ATTR uint32_t lastStrobeUs = 0;  // time of the last strobe; 0 = none yet
static volatile DRAM_ATTR uint32_t holdStartUs = 0;
static volatile DRAM_ATTR uint32_t holdCount = 0;
static volatile DRAM_ATTR uint32_t maxHoldUs = 0;
static volatile DRAM_ATTR uint32_t maxStrobeGapUs = 0;
static volatile DRAM_ATTR uint32_t longStrobes = 0;

// ---- Pin access ------------------------------------------------------------------

// GPIO number of each data bit, D0 first. Kept in RAM for the interrupt.
static DRAM_ATTR const uint8_t dataPins[8] = {PIN_D0, PIN_D1, PIN_D2, PIN_D3,
                                              PIN_D4, PIN_D5, PIN_D6, PIN_D7};

// Direct register writes: much faster than digitalWrite() and safe to use from
// an IRAM interrupt handler. All output pins used here are below GPIO32, so
// they live in the first output register.
#define OUT_HIGH(pin) (GPIO.out_w1ts = (1u << (pin)))
#define OUT_LOW(pin) (GPIO.out_w1tc = (1u << (pin)))

// Entries that can still be written. One slot is always left empty.
static inline uint32_t IRAM_ATTR freeSpace() { return RING - 1 - (head - tail); }

// Level of /STROBE as seen by the ESP32 (through U2). Low = strobe in progress.
static inline bool IRAM_ATTR strobeLow() { return !((GPIO.in >> PIN_STROBE) & 1); }

// Pulses /CLR of the BUSY flip-flop. BUSY goes low, /Q goes high and the U1
// latch becomes transparent again, ready for the next byte. The 74HCT74 needs
// a pulse of only about 20 ns; 1 us is plenty.
static inline void IRAM_ATTR clearBusyFlipFlop() {
    OUT_LOW(PIN_BUSY_CLR);
    ets_delay_us(1);
    OUT_HIGH(PIN_BUSY_CLR);
}

// Tells the computer the byte has been taken: an /ACKNLG pulse, then BUSY low.
// Computers that drive the port from the /ACKNLG interrupt (rather than by
// watching BUSY) send the next byte when the pulse ends.
static inline void IRAM_ATTR ackAndRelease() {
    OUT_LOW(PIN_ACK);
    ets_delay_us(ACK_PULSE_US);
    OUT_HIGH(PIN_ACK);
    clearBusyFlipFlop();
}

// The flip-flop's /PRE input is wired to /STROBE, and on a 74HCT74 an active
// /PRE overrides /CLR. Clearing while /STROBE is still low would therefore do
// nothing: BUSY would stay high, the computer would wait for it forever and,
// as it never strobes again, no interrupt would come to put things right.
// (Windows 95 reported this as a printer timeout.)
//
// A strobe is normally about 1 us long and is over before this interrupt even
// runs, but a computer that is interrupted in mid-strobe can hold it low for
// much longer. Waiting for that inside an interrupt handler would stall
// everything else on this core, so after 20 us the release is handed over to
// service(), which checks again every couple of milliseconds.
//
// Returns true if /STROBE has ended and the flip-flop can be cleared now.
static inline bool IRAM_ATTR strobeEnded() {
    for (int i = 0; i < 20 && strobeLow(); i++) ets_delay_us(1);
    return !strobeLow();
}

// ---- Interrupt handlers ------------------------------------------------------

// Runs on every falling edge of /STROBE. By the time it runs, the hardware has
// already raised BUSY and frozen the byte in U1, so nothing here is critical
// to within microseconds.
static void IRAM_ATTR strobeIsr(void*) {
    // Read all GPIO inputs at once: GPIO0-31 and GPIO32-39 are in two registers.
    uint32_t in0 = GPIO.in;
    uint32_t in1 = GPIO.in1.data;

    // Statistics: the time since the previous byte shows how fast the computer
    // is sending.
    uint32_t now = esp_timer_get_time();
    if (lastStrobeUs && now - lastStrobeUs > maxStrobeGapUs) maxStrobeGapUs = now - lastStrobeUs;
    lastStrobeUs = now;

    // Assemble the byte from the eight data pins, which are spread over both
    // input registers.
    uint8_t b = 0;
    for (int i = 0; i < 8; i++) {
        int pin = dataPins[i];
        uint32_t level = pin < 32 ? (in0 >> pin) & 1 : (in1 >> (pin - 32)) & 1;
        b |= level << i;
    }

    // Store it, and decide whether the computer may send another one straight
    // away. If not (buffer nearly full, or out of paper), BUSY is left high and
    // service() acknowledges this byte later.
    bool release;
    portENTER_CRITICAL_ISR(&mux);
    if (freeSpace() > 0) {
        ring[head & (RING - 1)] = b;
        head = head + 1;
        received = received + 1;
    }
    release = freeSpace() > HOLD_FREE && !paperIsOut;
    if (!release) {
        holding = true;
        holdStartUs = now;
        holdCount = holdCount + 1;
    }
    portEXIT_CRITICAL_ISR(&mux);

    if (!release) return;
    if (strobeEnded()) {
        ackAndRelease();
    } else {
        releasePending = true;  // service() acknowledges once /STROBE is high
        longStrobes = longStrobes + 1;
    }
}

// Runs on the falling edge of /INIT. The computer uses /INIT to reset the
// printer, normally at the start of a job. It is queued rather than acted on
// here so that bytes received before it are still printed first.
static void IRAM_ATTR initIsr(void*) {
    portENTER_CRITICAL_ISR(&mux);
    if (freeSpace() > 0) {
        ring[head & (RING - 1)] = INIT_MARKER;
        head = head + 1;
    }
    portEXIT_CRITICAL_ISR(&mux);
}

// ---- Public functions --------------------------------------------------------

void begin() {
    // Inputs, all from the computer through U1/U2. The data pins come from the
    // U1 latch outputs, which are always driven, so they need no pull-ups. The
    // control lines have 4.7 kOhm pull-ups on the computer side; the internal
    // pull-ups only matter if U2 is missing.
    for (int i = 0; i < 8; i++) pinMode(dataPins[i], INPUT);
    pinMode(PIN_STROBE, INPUT_PULLUP);
    pinMode(PIN_INIT, INPUT_PULLUP);
    pinMode(PIN_AUTOFEED, INPUT_PULLUP);

    // Outputs: /CLR of the BUSY flip-flop (idles high, i.e. inactive), and the
    // status lines through U3. Start "on line, paper present, no error".
    pinMode(PIN_BUSY_CLR, OUTPUT);
    pinMode(PIN_ACK, OUTPUT);
    pinMode(PIN_PE, OUTPUT);
    pinMode(PIN_SELECT, OUTPUT);
    pinMode(PIN_ERROR, OUTPUT);
    digitalWrite(PIN_BUSY_CLR, HIGH);
    digitalWrite(PIN_ACK, HIGH);
    digitalWrite(PIN_PE, LOW);
    digitalWrite(PIN_SELECT, HIGH);
    digitalWrite(PIN_ERROR, HIGH);

    // Interrupts on the falling edges of /STROBE and /INIT. ESP_INTR_FLAG_IRAM
    // lets them run while the flash cache is off (see the note on DRAM_ATTR
    // above). Level 3 is the highest priority that C handlers may use.
    gpio_install_isr_service(ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3);
    gpio_set_intr_type((gpio_num_t)PIN_STROBE, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add((gpio_num_t)PIN_STROBE, strobeIsr, nullptr);
    gpio_set_intr_type((gpio_num_t)PIN_INIT, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add((gpio_num_t)PIN_INIT, initIsr, nullptr);
    gpio_intr_enable((gpio_num_t)PIN_STROBE);
    gpio_intr_enable((gpio_num_t)PIN_INIT);

    // Configuring the pins and interrupts can itself produce a false /STROBE
    // (or /INIT) edge, which would start a one-byte "job" at every boot. Give
    // any such edge time to be handled, then throw away whatever arrived.
    // Anything the computer sent while the ESP32 was starting is lost too, as
    // it would be with a printer that was still switching on.
    delay(10);
    portENTER_CRITICAL(&mux);
    tail = head;
    received = 0;
    lastStrobeUs = 0;
    portEXIT_CRITICAL(&mux);

    // A flip-flop powers up in either state, and the false edge above may
    // have set it. Clear it so BUSY starts low.
    clearBusyFlipFlop();
}

int read(uint16_t* out, int max) {
    // Only this function advances `tail`, and only the producers advance
    // `head`, so no lock is needed: a snapshot of `head` is a safe upper limit.
    int n = 0;
    uint32_t h = head;
    while (n < max && tail != h) {
        out[n++] = ring[tail & (RING - 1)];
        tail = tail + 1;
    }
    return n;
}

// Safety net. If the flip-flop were ever left set with no byte waiting to be
// acknowledged (a noise spike on /STROBE can set it without the ESP32 seeing
// an interrupt), the computer would wait for BUSY forever. So, after two
// seconds without a strobe, clear it. When BUSY is already low this does
// nothing, so it is harmless to repeat.
static void clearIdleBusy() {
    static uint32_t lastClearUs = 0;
    uint32_t now = esp_timer_get_time();
    if (now - lastClearUs < 2000000 || now - lastStrobeUs < 2000000) return;
    lastClearUs = now;

    portENTER_CRITICAL(&mux);
    // Leave it alone if a byte is legitimately being held, if /STROBE is low
    // (a strobe is in progress) or if a /STROBE interrupt is pending: in that
    // last case a byte has just arrived and clearing now would unfreeze the
    // latch before the interrupt has read it.
    if (!holding && !releasePending && !paperIsOut && !strobeLow() && !(GPIO.status & (1u << PIN_STROBE))) {
        clearBusyFlipFlop();
    }
    portEXIT_CRITICAL(&mux);
}

void service() {
    clearIdleBusy();
    if (!releasePending && (!holding || paperIsOut)) return;  // nothing to do

    // Decide inside the lock, act outside it: the /ACKNLG pulse takes several
    // microseconds and should not hold up the interrupt handlers. The flag
    // test-and-clear inside the lock also guarantees that when the printer
    // task and the main loop call this at the same time, only one of them
    // acknowledges the byte.
    bool release = false;
    portENTER_CRITICAL(&mux);
    if (holding && !paperIsOut && freeSpace() >= RESUME_FREE) {
        // The emulator has caught up: the byte held back earlier can now be
        // acknowledged.
        holding = false;
        uint32_t held = (uint32_t)esp_timer_get_time() - holdStartUs;
        if (held > maxHoldUs) maxHoldUs = held;
        releasePending = true;
    }
    if (releasePending && !strobeLow()) {  // see strobeEnded()
        releasePending = false;
        release = true;
    }
    portEXIT_CRITICAL(&mux);
    if (release) ackAndRelease();
}

void inject(const uint8_t* data, size_t len) {
    // Leave twice HOLD_FREE entries free so that bytes still arriving on the
    // port at the same time do not find the buffer completely full.
    while (len > 0) {
        size_t n = 0;
        portENTER_CRITICAL(&mux);
        while (n < len && freeSpace() > HOLD_FREE * 2) {
            ring[head & (RING - 1)] = INJECTED | data[n++];
            head = head + 1;
        }
        portEXIT_CRITICAL(&mux);
        data += n;
        len -= n;
        if (len) delay(5);  // wait for the printer task to make room
    }
}

void setPaperOut(bool out) {
    if (out == paperIsOut) return;
    paperIsOut = out;
    if (out) {
        // BUSY itself cannot be forced high (only /STROBE can set the flip-
        // flop), but no byte is acknowledged from now on, so BUSY stays high
        // after the next one arrives. Computers normally check PE and /ERROR
        // before sending anyway.
        OUT_HIGH(PIN_PE);
        OUT_LOW(PIN_ERROR);
        OUT_LOW(PIN_SELECT);
    } else {
        OUT_LOW(PIN_PE);
        OUT_HIGH(PIN_ERROR);
        OUT_HIGH(PIN_SELECT);
        // Acknowledge the byte that arrived while out of paper, if there was
        // one; otherwise BUSY is already low.
        if (holding) service();
    }
}

bool paperOut() { return paperIsOut; }

bool autoFeedAsserted() { return digitalRead(PIN_AUTOFEED) == LOW; }

uint32_t bytesReceived() { return received; }

size_t buffered() { return head - tail; }

Stats stats() {
    Stats s;
    s.holding = holding;
    s.holdCount = holdCount;
    s.maxHoldMs = maxHoldUs / 1000;
    s.maxStrobeGapMs = maxStrobeGapUs / 1000;
    s.msSinceStrobe = lastStrobeUs ? (uint32_t)(esp_timer_get_time() - lastStrobeUs) / 1000 : 0;
    s.longStrobes = longStrobes;
    return s;
}

void resetStats() {
    holdCount = 0;
    maxHoldUs = 0;
    maxStrobeGapUs = 0;
    longStrobes = 0;
    lastStrobeUs = 0;
}

}  // namespace parport
