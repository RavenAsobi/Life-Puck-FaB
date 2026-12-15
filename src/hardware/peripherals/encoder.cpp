#include "encoder.h"

#if HAS_ROTARY_ENCODER

#include <Arduino.h>

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

#if ENCODER_PULSE_MODE
// The JC3636K718C knob is NOT a quadrature encoder: it is two switches, one per
// direction. Measured waveform per detent (raw edge trace):
//   - both pins idle HIGH (10k pull-ups);
//   - the LEADING pin goes LOW for 40-80ms, then HIGH. Which pin leads is the
//     direction: A (GPIO2) counter-clockwise, B (GPIO1) clockwise;
//   - the OTHER pin emits a ~10-edge coupled burst, edges 3-60us apart.
// Counting edges nets each detent to zero (the burst cancels the pulse), and
// so does quadrature decoding. This decoder measures how long each pin stays
// LOW and counts only the long lows, which works the same for slow and fast
// turns.
static volatile int32_t  s_delta = 0;   // detents pending, ISR-owned
static volatile uint32_t s_fall_us[2] = {0, 0};
static volatile bool     s_is_low[2]  = {false, false};
static volatile uint32_t s_last_accept_us = 0;
static volatile int8_t   s_last_dir = 0;

static inline void IRAM_ATTR edge_event(uint8_t idx, uint8_t pin, int8_t dir) {
    uint32_t now = micros();
    if (digitalRead(pin) == LOW) {
        if (!s_is_low[idx]) { s_is_low[idx] = true; s_fall_us[idx] = now; }
        return;
    }
    if (!s_is_low[idx]) return;
    s_is_low[idx] = false;

    uint32_t width = (uint32_t)(now - s_fall_us[idx]);
    if (width < ENCODER_MIN_LOW_US) return;                   // coupling burst
    // Re-arm guard: short for another step the same way, long for a reversal,
    // or wide coupling during a fast turn registers as a reverse step.
    uint32_t since = (uint32_t)(now - s_last_accept_us);
    uint32_t need  = (dir == s_last_dir) ? ENCODER_REARM_US
                                         : ENCODER_REVERSE_GUARD_US;
    if (since < need) return;

    s_last_accept_us = now;
    s_last_dir = dir;
    s_delta += dir;
}

static void IRAM_ATTR isr_ccw(void) { edge_event(0, ENCODER_PIN_A, -1); }
static void IRAM_ATTR isr_cw(void)  { edge_event(1, ENCODER_PIN_B, +1); }

void Encoder_Init(void) {
    pinMode(ENCODER_PIN_A, INPUT_PULLUP);
    pinMode(ENCODER_PIN_B, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(ENCODER_PIN_A), isr_ccw, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENCODER_PIN_B), isr_cw,  CHANGE);
    printf("[Encoder] pulse-width mode: CCW=GPIO%d CW=GPIO%d (min low %dus)\n",
           ENCODER_PIN_A, ENCODER_PIN_B, ENCODER_MIN_LOW_US);
}

int32_t Encoder_TakeDelta(void) {
    portENTER_CRITICAL(&s_mux);
    int32_t d = s_delta;
    s_delta = 0;
    portEXIT_CRITICAL(&s_mux);
    return d;
}

#else  // classic quadrature (other boards, if ever needed)

static volatile int32_t s_raw  = 0;
static volatile uint8_t s_prev = 0;
static int32_t          s_reported = 0;   // raw counts already handed out as detents
static const int8_t QUAD_TABLE[16] = {
     0, -1,  1,  0,   1,  0,  0, -1,
    -1,  0,  0,  1,   0,  1, -1,  0
};

static void IRAM_ATTR isr_quad(void) {
    uint8_t cur = (uint8_t)((digitalRead(ENCODER_PIN_A) << 1) | digitalRead(ENCODER_PIN_B));
    s_raw += QUAD_TABLE[(s_prev << 2) | cur];
    s_prev = cur;
}

void Encoder_Init(void) {
    pinMode(ENCODER_PIN_A, INPUT_PULLUP);
    pinMode(ENCODER_PIN_B, INPUT_PULLUP);
    s_prev = (uint8_t)((digitalRead(ENCODER_PIN_A) << 1) | digitalRead(ENCODER_PIN_B));
    attachInterrupt(digitalPinToInterrupt(ENCODER_PIN_A), isr_quad, CHANGE);
    attachInterrupt(digitalPinToInterrupt(ENCODER_PIN_B), isr_quad, CHANGE);
    printf("[Encoder] quadrature mode: A=%d B=%d counts/detent=%d\n",
           ENCODER_PIN_A, ENCODER_PIN_B, ENCODER_COUNTS_PER_DETENT);
}

int32_t Encoder_TakeDelta(void) {
    // Emit whole detents only; the remainder stays in s_reported so a slow
    // turn is never rounded away.
    portENTER_CRITICAL(&s_mux);
    int32_t d = (s_raw - s_reported) / ENCODER_COUNTS_PER_DETENT;
    s_reported += d * ENCODER_COUNTS_PER_DETENT;
    portEXIT_CRITICAL(&s_mux);
    return d;
}

#endif

#else  // !HAS_ROTARY_ENCODER

void    Encoder_Init(void)      {}
int32_t Encoder_TakeDelta(void) { return 0; }

#endif
