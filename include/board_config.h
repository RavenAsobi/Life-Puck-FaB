#pragma once

// *** AUTO-DETECT VIA PLATFORMIO ***
// Kein manuelles Kommentieren mehr!
//
// Supported envs:
//   board_1_85B -> ESP32-S3-Touch-LCD-1.85B  (ST77916, 360x360, direct resets)
//   board_1_85C -> ESP32-S3-Touch-LCD-1.85C  (ST77916, 360x360, TCA9554)
//   board_1_85  -> ESP32-S3-Touch-LCD-1.85   (ST77916, 360x360, TCA9554)
//   board_1_43C -> ESP32-S3-Touch-AMOLED-1.43C (SH8601, 466x466, no expander)
//   board_knob  -> Guition JC3636K718C knob (ST77916, 360x360, knob, WS2812 ring)

#if defined(BOARD_1_85B)
    // Waveshare 1.85B Arduino demo (see docs/ESP32-S3-Touch-LCD-1.85B.md).
    #define HAS_GPIO_EXTENDER  0
    #define DISPLAY_IS_AMOLED  0
    #define HAS_PWR_LATCH_GPIO 0  // PWR key is handled by hardware, not GPIO6/7
    #define LCD_PIN_RST        3
    #define TOUCH_PIN_RST      1
    #define BOARD_NAME "ESP32-S3-Touch-LCD-1.85B"

#elif defined(BOARD_1_85C)
    #define HAS_GPIO_EXTENDER  1
    #define DISPLAY_IS_AMOLED  0
    #define HAS_PWR_LATCH_GPIO 1

    // TCA9554 (GPIO Extender)
    #define EXIO_PIN_SDA  8
    #define EXIO_PIN_SCL  17
    #define EXIO_PIN_INT  16

    // Reset Pins via EXIO
    #define LCD_PIN_RST   -1
    #define TOUCH_PIN_RST -1

    #define BOARD_NAME "ESP32-S3-Touch-LCD-1.85C"

#elif defined(BOARD_1_85)
    #define HAS_GPIO_EXTENDER  1  // ← Demo zeigt: nicht-C hat AUCH GPIO-Expander!
    #define DISPLAY_IS_AMOLED  0
    #define HAS_PWR_LATCH_GPIO 1

    // TCA9554 (GPIO Extender) - wie bei C-Variante
    #define EXIO_PIN_SDA  8
    #define EXIO_PIN_SCL  17
    #define EXIO_PIN_INT  16

    // Reset Pins via EXIO (wie Demo zeigt)
    #define LCD_PIN_RST   14  // Kann trotzdem direkt sein
    #define TOUCH_PIN_RST -1  // ← Demo: Touch Reset über EXIO!

    #define BOARD_NAME "ESP32-S3-Touch-LCD-1.85"

#elif defined(BOARD_1_43C)
    // ESP32-S3-Touch-AMOLED-1.43C
    // Pins aus Waveshare BSP: 02_Example/arduino_v3.3.0/06_LVGL_V9_Test/bsp_config.h
    // Verifiziert gegen 04_Schematic/ESP32-S3-Touch-AMOLED-1.43C-Schematic.pdf
    #define HAS_GPIO_EXTENDER  0   // Kein TCA9554 - alle Resets direkt an GPIO
    #define DISPLAY_IS_AMOLED  1   // Helligkeit via MIPI-Befehl 0x51, kein PWM-Backlight
    #define HAS_PWR_LATCH_GPIO 0   // Power-Latch ist Hardware (ECJ23001 + K2), kein GPIO-Hold

    #define LCD_PIN_RST   13
    #define TOUCH_PIN_RST 16

    #define BOARD_NAME "ESP32-S3-Touch-AMOLED-1.43C"

#elif defined(BOARD_KNOB)
    // Guition JC3636K718C knob display: ST77916 360x360 round LCD, CST816 touch,
    // a two-switch knob, 13 WS2812 LEDs, 16MB flash / 8MB PSRAM. Pins match the
    // manufacturer demo (JC3636K718_knob_EN, pincfg.h). Not the K518C, whose
    // pinout is different; the K718C is the one with the LED ring.
    #define HAS_GPIO_EXTENDER  0
    #define DISPLAY_IS_AMOLED  0
    #define HAS_PWR_LATCH_GPIO 0   // hard slide switch, no soft power latch

    #define LCD_PIN_RST   17
    #define TOUCH_PIN_RST 8

    #define BOARD_NAME "Guition JC3636K718C knob"

#else
    #error "Select board_1_85B, board_1_85C, board_1_85, board_1_43C or board_knob in PlatformIO"
#endif


// ========================================
// DISPLAY GEOMETRIE
// ========================================
#if defined(BOARD_1_43C)
    #define LCD_WIDTH  466
    #define LCD_HEIGHT 466
#else
    #define LCD_WIDTH  360
    #define LCD_HEIGHT 360
#endif


// ========================================
// LCD PINS (QSPI)
// ========================================
#if defined(BOARD_1_43C)
    #define LCD_PIN_CS     15
    #define LCD_PIN_SCK    14
    #define LCD_PIN_DATA0   9
    #define LCD_PIN_DATA1  10
    #define LCD_PIN_DATA2  11
    #define LCD_PIN_DATA3  12
    #define LCD_PIN_TE      8
    #define LCD_PIN_BL     -1   // AMOLED: kein Backlight-Pin! GPIO5 ist hier die Batterie-LED.
#elif defined(BOARD_KNOB)
    #define LCD_PIN_CS     12
    #define LCD_PIN_SCK    11
    #define LCD_PIN_DATA0  13
    #define LCD_PIN_DATA1  14
    #define LCD_PIN_DATA2  15
    #define LCD_PIN_DATA3  16
    #define LCD_PIN_TE     -1      // no TE line documented for this board
    #define LCD_PIN_BL     21      // LEDC PWM
#else
    #define LCD_PIN_CS     21
    #define LCD_PIN_SCK    40
    #define LCD_PIN_DATA0  46
    #define LCD_PIN_DATA1  45
    #define LCD_PIN_DATA2  42
    #define LCD_PIN_DATA3  41
    #define LCD_PIN_TE     18
    #define LCD_PIN_BL      5
#endif


// ========================================
// I2C PINS (Hauptsystem)
// ========================================
#if defined(BOARD_1_43C)
    #define I2C_SDA_PIN    47
    #define I2C_SCL_PIN    48
#elif defined(BOARD_KNOB)
    // CST816 bus has internal SDA/SCL pull-ups on this board.
    #define I2C_SDA_PIN    9
    #define I2C_SCL_PIN    10
#else
    #define I2C_SDA_PIN    11
    #define I2C_SCL_PIN    10
#endif


// ========================================
// TOUCH PINS (unterschiedlich je Board!)
// ========================================
#if defined(BOARD_1_85C) || defined(BOARD_1_85B)
    // C-Variante: Touch über Haupt-I2C
    #define TOUCH_PIN_SDA  I2C_SDA_PIN  // 11
    #define TOUCH_PIN_SCL  I2C_SCL_PIN  // 10
    #define TOUCH_PIN_INT  4
    #define TOUCH_USES_WIRE1  0
#elif defined(BOARD_1_43C)
    // 1.43C: Touch hängt am Haupt-I2C (47/48), Reset direkt an GPIO16
    #define TOUCH_PIN_SDA  I2C_SDA_PIN  // 47
    #define TOUCH_PIN_SCL  I2C_SCL_PIN  // 48
    #define TOUCH_PIN_INT  17
    #define TOUCH_USES_WIRE1  0
#elif defined(BOARD_KNOB)
    // CST816 at I2C address 0x15, on the main bus.
    #define TOUCH_PIN_SDA  I2C_SDA_PIN  // 9
    #define TOUCH_PIN_SCL  I2C_SCL_PIN  // 10
    #define TOUCH_PIN_INT  7
    #define TOUCH_USES_WIRE1  0
#else
    // Nicht-C: Touch hat separaten I2C-Bus (Demo-Werte!)
    #define TOUCH_PIN_SDA  1   // ← Demo: CST816_SDA_PIN = 1
    #define TOUCH_PIN_SCL  3   // ← Demo: CST816_SCL_PIN = 3
    #define TOUCH_PIN_INT  4
    #define TOUCH_USES_WIRE1  1
#endif


// ========================================
// AUDIO (I2S)
// ========================================
// WARNING: on the 1.43C, GPIO47/48 are the I2C bus. Using the 1.85 audio pins
// there silently re-assigns them to I2S and kills touch after audio init.
#if defined(BOARD_1_85B)
    #define AUDIO_I2S_BCLK   48
    #define AUDIO_I2S_LRC    38
    #define AUDIO_I2S_DOUT   47
    #define AUDIO_I2S_MCLK    2
    #define AUDIO_AMP_EN      9
    #define HAS_CODEC_ES8311  1
#elif defined(BOARD_1_43C)
    // ES8311 codec (see Waveshare bsp_config.h)
    #define AUDIO_I2S_BCLK   39   // CODEC_I2S_SCLK
    #define AUDIO_I2S_LRC    40   // CODEC_I2S_LRCK
    #define AUDIO_I2S_DOUT   41   // CODEC_I2S_DSDIN
    #define AUDIO_I2S_MCLK   38
    #define AUDIO_AMP_EN     46   // NS4150B control
    // NOTE: this board routes audio through an ES8311 codec that must be
    // configured over I2C before it will make any sound. Correct pins here only
    // stop I2S from stealing the I2C bus; actual audio needs an ES8311 driver.
    #define HAS_CODEC_ES8311 1
#elif defined(BOARD_KNOB)
    // PCM5100A DAC on BCK 3 / WS 45 / DO 42 with the amp enable on GPIO46 (which
    // must not be pulled up), plus a PDM mic on 5/4. Not supported yet: with no
    // pins set, simple_audio skips I2S entirely. Do not inherit the 1.85 pins,
    // they collide with this board's peripherals.
    #define AUDIO_I2S_BCLK   -1
    #define AUDIO_I2S_LRC    -1
    #define AUDIO_I2S_DOUT   -1
    #define AUDIO_AMP_EN     -1
    #define HAS_CODEC_ES8311 0
#else
    #define AUDIO_I2S_BCLK   48
    #define AUDIO_I2S_LRC    38
    #define AUDIO_I2S_DOUT   47
    #define AUDIO_AMP_EN     -1
    #define HAS_CODEC_ES8311 0
#endif


// ========================================
// BATTERIE / POWER
// ========================================
#if defined(BOARD_1_85B)
    #define HAS_BATTERY_GAUGE_BQ27220 1
    #define BAT_GAUGE_I2C_ADDRESS 0x55
    #define BAT_ADC_GPIO       -1  // No ADC divider on this board
    #define BAT_DIVIDER_RATIO  1.0f
    #define BAT_LED_GPIO       -1
    #define BAT_CHG_STAT_GPIO  -1
#elif defined(BOARD_1_43C)
    // Schematic: R5/R7 = 200K/200K -> BAT_ADC = VBAT / 2
    #define BAT_ADC_GPIO        4
    #define BAT_DIVIDER_RATIO   2.0f
    #define BAT_LED_GPIO        5   // Software-LED (nicht der Ladestatus!)
    #define BAT_CHG_STAT_GPIO   7   // ETA6098 STAT: low = lädt
#elif defined(BOARD_KNOB)
    // GPIO6 through a ~10k/10k divider (V_adc = V_bat/2). No charger STAT pin
    // on this board, so charge state can only be inferred from voltage.
    #define BAT_ADC_GPIO        6
    #define BAT_DIVIDER_RATIO   2.0f
    #define BAT_LED_GPIO        -1
    #define BAT_CHG_STAT_GPIO   -1
#else
    #define BAT_ADC_GPIO        8
    #define BAT_DIVIDER_RATIO   3.0f
    #define BAT_LED_GPIO        -1
    #define BAT_CHG_STAT_GPIO   -1
#endif

#ifndef HAS_BATTERY_GAUGE_BQ27220
    #define HAS_BATTERY_GAUGE_BQ27220 0
#endif

// ========================================
// NAVIGATION BUTTON
// ========================================
// The BOOT button is the one user button reachable from firmware on these
// boards. Short press = back, long press = close everything.
//
// GPIO0 is a strapping pin: holding it while the board RESETS enters ROM
// download mode. That only matters at boot, so a runtime button is safe -
// but do not hold it while power-cycling. Set to -1 to disable.
// Off by default. Never enable it on the knob board: GPIO0 there is the LED
// ring's data line.
#if defined(BOARD_1_85B)
    #define NAV_BUTTON_GPIO 0
#else
    #define NAV_BUTTON_GPIO -1
#endif
#define NAV_BUTTON_ACTIVE_LOW 1


// ========================================
// ROTARY ENCODER (board_knob only)
// ========================================
#if defined(BOARD_KNOB)
    #define HAS_ROTARY_ENCODER 1
    // NOT a quadrature encoder: two switches, one per direction, and which pin
    // goes low first is the direction. The measured waveform and the
    // pulse-width decoder are described in encoder.cpp.
    #define ENCODER_PIN_A      2    // counter-clockwise
    #define ENCODER_PIN_B      1    // clockwise
    #define ENCODER_PULSE_MODE 1
    // A real detent holds the leading pin LOW for 40-80ms; the coupled burst
    // on the other pin flickers low for 3-60us. Shorter lows are coupling.
    #define ENCODER_MIN_LOW_US  5000
    // Minimum gap before another step the same way.
    #define ENCODER_REARM_US    20000
    // Minimum gap before a step the OTHER way: in fast turns the burst now and
    // then stays low long enough to pass the width test, which would otherwise
    // show up as a step backwards.
    #define ENCODER_REVERSE_GUARD_US 120000

    // The enclosure exposes no knob press (only the slide power switch and the
    // 3.5mm jack). The base board's button SW1 is on GPIO0, the LED ring's data
    // line, so it cannot serve as one.
    #define ENCODER_PIN_BTN    -1
    #define ENCODER_BTN_ACTIVE_LOW 1

    // Quadrature decoding only; unused in pulse mode.
    #define ENCODER_COUNTS_PER_DETENT 1
#else
    #define HAS_ROTARY_ENCODER 0
    #define ENCODER_PULSE_MODE 0
#endif

// ========================================
// WS2812 LED RING (board_knob / JC3636K718C)
// ========================================
// 13x WS2812E-1313, GRB, data on GPIO0 - which is also the BOOT strapping pin.
// Driven by led_ring.cpp, mirroring the life arc.
// NAV_BUTTON_GPIO must stay -1 here: driving GPIO0 as a button would fight the
// LED data line.
#if defined(BOARD_KNOB)
  #define HAS_LED_RING   1
  #define LED_RING_GPIO  0
  #define LED_RING_COUNT 13
  // Where the LEDs sit, seen from the front: the screen angle of the FIRST LED
  // in the data chain (LVGL convention: 0 = 3 o'clock, 90 = 6 o'clock,
  // clockwise), and 1 if the chain then runs counter-clockwise.
  // Measured: LED 0 sits at 12 o'clock and the chain runs clockwise.
  #define LED_RING_LED0_DEG 270
  #define LED_RING_CCW      0
#else
  #define HAS_LED_RING   0
#endif
