#include "led_ring.h"

#if HAS_LED_RING

#include <Arduino.h>
#include <math.h>
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"

// ============================================================================
// WS2812 driver on the ESP-IDF RMT TX peripheral, with DMA so a whole frame
// (13 LEDs x 24 bits) goes out of one buffer with no mid-frame refill.
//
// Nothing else may drive GPIO0: an I2S driver left with its default pin config
// routes its master clock there (see simple_audio.cpp) and the ring stops
// accepting frames.
// ============================================================================

#if !defined(LED_RING_LED0_DEG) || !defined(LED_RING_CCW)
  #error "board_config.h must define LED_RING_LED0_DEG and LED_RING_CCW for a board with an LED ring"
#endif

#define RMT_HZ      40000000          // 25ns per tick: fine enough to centre the E-1313 windows
// Bit timing centred on the WS2812E-1313 datasheet (Worldsemi), which is
// STRICTER than generic WS2812B: T0H 220-380ns, T0L/T1H/T1L 580ns-1us, period
// >= 1.25us, reset > 280us. espressif/led_strip's WS2812 model
// (0.3/0.9/0.9/0.3us) has T1L below the 580ns minimum.
#define NS_TO_TICKS(ns) ((ns) / 25)
#define T0H_TICKS   NS_TO_TICKS(325)   // 220-380ns
#define T0L_TICKS   NS_TO_TICKS(950)   // 580-1000ns; 0-bit period 1275ns
#define T1H_TICKS   NS_TO_TICKS(750)   // 580-1000ns
#define T1L_TICKS   NS_TO_TICKS(650)   // 580-1000ns; 1-bit period 1400ns
// Explicit reset/latch symbol after every frame: 300us total, spec > 280us.
#define RESET_HALF_TICKS NS_TO_TICKS(150000)
// Copies of each frame. The data line has little margin: 3.3V from GPIO0 (100R,
// no level shifter) into LEDs supplied from VCC_OUT (measured 3.98-4.53V),
// against VIH = 0.7 x VDD. WS2812s latch each valid frame, so raising this to 3
// is a cheap fix if occasional wrong colours ever appear (~0.7ms per copy).
#define LED_RING_FRAME_REPEATS 1

static rmt_channel_handle_t s_chan = NULL;
static rmt_encoder_handle_t s_copy = NULL;
static rmt_symbol_word_t    s_items[LED_RING_COUNT * 24 + 1];   // +1: reset symbol
static uint8_t              s_grb[LED_RING_COUNT * 3];          // GRB order, as the ring expects
static bool                 s_ready  = false;
static uint8_t              s_bright = 60;

static void ring_flush(void)
{
    if (!s_ready) return;

    size_t k = 0;
    for (size_t i = 0; i < sizeof(s_grb); i++) {
        uint8_t v = (uint8_t)((s_grb[i] * (uint16_t)s_bright) / 255);   // brightness
        for (int bit = 7; bit >= 0; bit--) {
            bool one = (v >> bit) & 1;
            s_items[k].level0    = 1;
            s_items[k].duration0 = one ? T1H_TICKS : T0H_TICKS;
            s_items[k].level1    = 0;
            s_items[k].duration1 = one ? T1L_TICKS : T0L_TICKS;
            k++;
        }
    }
    s_items[k].level0    = 0;          // reset/latch: hold the line low
    s_items[k].duration0 = RESET_HALF_TICKS;
    s_items[k].level1    = 0;
    s_items[k].duration1 = RESET_HALF_TICKS;
    k++;

    bool ok = true;
    for (int rep = 0; rep < LED_RING_FRAME_REPEATS; rep++) {
        rmt_transmit_config_t tcfg = {};
        ok = ok && (rmt_transmit(s_chan, s_copy, s_items, k * sizeof(rmt_symbol_word_t), &tcfg) == ESP_OK)
                && (rmt_tx_wait_all_done(s_chan, 100) == ESP_OK);
    }
    static uint32_t last_err = 0;
    if (!ok && millis() - last_err > 3000) {
        last_err = millis();
        printf("[LedRing] transmit FAILED (%u symbols)\n", (unsigned)k);
    }
}

static inline void set_rgb(int idx, uint8_t r, uint8_t g, uint8_t b)
{
    if (idx < 0 || idx >= LED_RING_COUNT) return;
    s_grb[idx * 3 + 0] = g;
    s_grb[idx * 3 + 1] = r;
    s_grb[idx * 3 + 2] = b;
}

void LedRing_Init(void)
{
    rmt_tx_channel_config_t cfg = {};
    cfg.gpio_num          = (gpio_num_t)LED_RING_GPIO;
    cfg.clk_src           = RMT_CLK_SRC_DEFAULT;
    cfg.resolution_hz     = RMT_HZ;
    cfg.mem_block_symbols = 1024;        // with DMA this sizes the DMA buffer: whole frame fits
    cfg.trans_queue_depth = 4;
    cfg.flags.with_dma    = 1;
    rmt_copy_encoder_config_t ecfg = {};
    if (rmt_new_tx_channel(&cfg, &s_chan) != ESP_OK ||
        rmt_new_copy_encoder(&ecfg, &s_copy) != ESP_OK ||
        rmt_enable(s_chan) != ESP_OK) {
        printf("[LedRing] RMT init FAILED on GPIO%d\n", LED_RING_GPIO);
        return;
    }
    s_ready = true;
    printf("[LedRing] %d LEDs on GPIO%d (RMT + DMA), brightness %d, LED0 at %d deg %s\n",
           LED_RING_COUNT, LED_RING_GPIO, s_bright, (int)LED_RING_LED0_DEG,
           LED_RING_CCW ? "counter-clockwise" : "clockwise");

    // Boot self-test: red, green, blue, off.
    LedRing_SetAll(255, 0, 0); delay(500);
    LedRing_SetAll(0, 255, 0); delay(500);
    LedRing_SetAll(0, 0, 255); delay(500);
    LedRing_Off();
}

void LedRing_SetBrightness(uint8_t brightness) { s_bright = brightness; ring_flush(); }

void LedRing_SetArc(float start_deg, float sweep_deg, uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_ready) return;
    memset(s_grb, 0, sizeof(s_grb));

    const float slot = 360.0f / (float)LED_RING_COUNT;   // each LED's slice of the circle
    const float half = slot / 2.0f;
    for (int i = 0; i < LED_RING_COUNT && sweep_deg > 0.0f; i++) {
        // Where this LED's centre sits, measured clockwise from the arc start.
        float led_deg = (float)LED_RING_LED0_DEG + (LED_RING_CCW ? -slot : slot) * (float)i;
        float c = fmodf(led_deg - start_deg, 360.0f);
        if (c < 0.0f) c += 360.0f;

        // How far the arc has swept through this LED's slice. The slice is
        // clipped at the start, so an LED whose centre is inside the arc lights
        // from the first degree and one whose centre is just before the start
        // stays dark. At the moving end the LED fades in step by step instead
        // of snapping on, so every knob detent shows.
        float lo = (c - half < 0.0f) ? 0.0f : c - half;
        float t  = (sweep_deg >= 360.0f) ? 1.0f : (sweep_deg - lo) / (c + half - lo);
        if (t <= 0.0f) continue;
        if (t > 1.0f) t = 1.0f;
        // LED light output is linear, the eye is not: gamma-correct so a slice
        // that is a quarter covered looks a quarter lit, not half.
        float k = powf(t, 2.2f);
        set_rgb(i, (uint8_t)(r * k + 0.5f), (uint8_t)(g * k + 0.5f), (uint8_t)(b * k + 0.5f));
    }
    ring_flush();
}

void LedRing_SetAll(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_ready) return;
    for (int i = 0; i < LED_RING_COUNT; i++) set_rgb(i, r, g, b);
    ring_flush();
}

void LedRing_Off(void)
{
    if (!s_ready) return;
    memset(s_grb, 0, sizeof(s_grb));
    ring_flush();
}

#else   // !HAS_LED_RING

void LedRing_Init(void)                                      {}
void LedRing_SetArc(float, float, uint8_t, uint8_t, uint8_t) {}
void LedRing_SetAll(uint8_t, uint8_t, uint8_t)               {}
void LedRing_Off(void)                                       {}
void LedRing_SetBrightness(uint8_t)                          {}

#endif
