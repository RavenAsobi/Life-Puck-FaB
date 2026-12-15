/**
 * @file Display_SH8601.cpp
 * @brief SH8601 AMOLED driver for ESP32-S3-Touch-AMOLED-1.43C (466x466, QSPI)
 *
 * Ported from the Waveshare BSP:
 *   ESP32-S3-Touch-AMOLED-1.43C-main/02_Example/arduino_v3.3.0/06_LVGL_V9_Test/
 *     esp32_s3_touch_amoled_1.43c.cpp
 * Init command table and panel setup are kept identical to the vendor code.
 */

#include "Display_SH8601.h"
#include "board_config.h"

#include <Arduino.h>
#include <lvgl.h>
#include <stdlib.h>
#include <string.h>

#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_sh8601.h"

// QSPI opcode used when sending a parameter write to the panel.
#define LCD_OPCODE_WRITE_CMD (0x02ULL)

static esp_lcd_panel_handle_t panel_handle = NULL;
static esp_lcd_panel_io_handle_t io_handle = NULL;

uint8_t LCD_Backlight = 50;

// Vendor init sequence - do not reorder.
// 0x2A/0x2B set the 466x466 active window (col 6..471, row 0..465).
static const sh8601_lcd_init_cmd_t lcd_init_cmds[] = {
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 0},
    {0x51, (uint8_t[]){0xFF}, 1, 0},
    {0x36, (uint8_t[]){0xC0}, 1, 0},
    {0x63, (uint8_t[]){0xFF}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 0},
    {0x11, (uint8_t[]){0x00}, 0, 100},
    {0x29, (uint8_t[]){0x00}, 0, 0},
};

static int QSPI_Init(void)
{
  spi_bus_config_t buscfg = {};
  buscfg.sclk_io_num = LCD_PIN_SCK;
  buscfg.data0_io_num = LCD_PIN_DATA0;
  buscfg.data1_io_num = LCD_PIN_DATA1;
  buscfg.data2_io_num = LCD_PIN_DATA2;
  buscfg.data3_io_num = LCD_PIN_DATA3;
  buscfg.max_transfer_sz = (EXAMPLE_LCD_WIDTH * EXAMPLE_LCD_HEIGHT * 2);

  if (spi_bus_initialize(ESP_PANEL_HOST_SPI_ID_DEFAULT, &buscfg, SPI_DMA_CH_AUTO) != ESP_OK)
  {
    printf("[LCD] SPI bus init failed\r\n");
    return 0;
  }

  esp_lcd_panel_io_spi_config_t io_config = {};
  io_config.cs_gpio_num = LCD_PIN_CS;
  io_config.dc_gpio_num = -1;
  io_config.spi_mode = ESP_PANEL_LCD_SPI_MODE;
  io_config.pclk_hz = ESP_PANEL_LCD_SPI_CLK_HZ;
  io_config.trans_queue_depth = 2;
  io_config.on_color_trans_done = NULL;
  io_config.user_ctx = NULL;
  io_config.lcd_cmd_bits = 32;
  io_config.lcd_param_bits = 8;
  io_config.flags.quad_mode = true;

  if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)ESP_PANEL_HOST_SPI_ID_DEFAULT,
                               &io_config, &io_handle) != ESP_OK)
  {
    printf("[LCD] panel IO init failed\r\n");
    return 0;
  }

  sh8601_vendor_config_t vendor_config = {};
  vendor_config.init_cmds = lcd_init_cmds;
  vendor_config.init_cmds_size = sizeof(lcd_init_cmds) / sizeof(lcd_init_cmds[0]);
  vendor_config.flags.use_qspi_interface = 1;

  esp_lcd_panel_dev_config_t panel_config = {};
  panel_config.reset_gpio_num = LCD_PIN_RST;
  panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  panel_config.bits_per_pixel = EXAMPLE_LCD_COLOR_BITS;
  panel_config.vendor_config = &vendor_config;

  printf("[LCD] Install SH8601 panel driver\r\n");
  if (esp_lcd_new_panel_sh8601(io_handle, &panel_config, &panel_handle) != ESP_OK)
  {
    printf("[LCD] SH8601 panel create failed\r\n");
    return 0;
  }

  esp_lcd_panel_reset(panel_handle);
  esp_lcd_panel_init(panel_handle);
  // Vendor BSP: this panel needs an 8px column gap.
  esp_lcd_panel_set_gap(panel_handle, 0x08, 0);
  esp_lcd_panel_disp_on_off(panel_handle, true);

  return 1;
}

// Bring-up aid: paint the panel directly, bypassing LVGL entirely.
// If this shows colour, the SPI/panel path is good and any remaining
// black screen is an LVGL-side problem.
#ifndef SH8601_BRINGUP_TEST
#define SH8601_BRINGUP_TEST 1
#endif

static void sh8601_fill(uint16_t rgb565)
{
  const uint32_t band_lines = 32;
  uint16_t *buf = (uint16_t *)heap_caps_malloc(EXAMPLE_LCD_WIDTH * band_lines * sizeof(uint16_t),
                                               MALLOC_CAP_DMA);
  if (!buf)
  {
    printf("[LCD] fill: DMA alloc FAILED\r\n");
    return;
  }
  // Panel wants big-endian RGB565.
  uint16_t swapped = (uint16_t)((rgb565 >> 8) | (rgb565 << 8));
  for (uint32_t i = 0; i < EXAMPLE_LCD_WIDTH * band_lines; i++)
    buf[i] = swapped;

  for (uint32_t y = 0; y < EXAMPLE_LCD_HEIGHT; y += band_lines)
  {
    uint32_t h = (y + band_lines > EXAMPLE_LCD_HEIGHT) ? (EXAMPLE_LCD_HEIGHT - y) : band_lines;
    esp_err_t e = esp_lcd_panel_draw_bitmap(panel_handle, 0, y, EXAMPLE_LCD_WIDTH, y + h, buf);
    if (e != ESP_OK)
      printf("[LCD] draw_bitmap y=%lu err=%d\r\n", (unsigned long)y, (int)e);
  }
  heap_caps_free(buf);
}

void SH8601_Init()
{
  if (!QSPI_Init())
  {
    printf("[LCD] SH8601 Failed to be initialized\r\n");
    return;
  }

#if SH8601_BRINGUP_TEST
  // Force full brightness first - NVS-restored brightness is applied later.
  Set_Backlight(100);
  printf("[LCD] bringup: RED\r\n");
  sh8601_fill(0xF800);
  vTaskDelay(pdMS_TO_TICKS(700));
  printf("[LCD] bringup: GREEN\r\n");
  sh8601_fill(0x07E0);
  vTaskDelay(pdMS_TO_TICKS(700));
  printf("[LCD] bringup: BLUE\r\n");
  sh8601_fill(0x001F);
  vTaskDelay(pdMS_TO_TICKS(700));
  printf("[LCD] bringup: done\r\n");
#endif

  // Clear to black so the panel does not show init garbage.
  sh8601_fill(0x0000);
}

void LCD_Init()
{
  // Reset pin is a direct GPIO on this board (no TCA9554 expander).
  // esp_lcd_panel_reset() drives it, but configure it explicitly first.
  gpio_config_t io_conf = {};
  io_conf.pin_bit_mask = (1ULL << LCD_PIN_RST);
  io_conf.mode = GPIO_MODE_OUTPUT;
  io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
  gpio_config(&io_conf);
  gpio_set_level((gpio_num_t)LCD_PIN_RST, 1);

  SH8601_Init();
  Touch_Init();
}

void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t *color)
{
  uint32_t size = (uint32_t)(Xend - Xstart + 1) * (uint32_t)(Yend - Ystart + 1);

  // One-shot: confirm LVGL is actually reaching the panel.
  static bool logged_first_flush = false;
  if (!logged_first_flush)
  {
    logged_first_flush = true;
    printf("[LCD] first LVGL flush: (%u,%u)-(%u,%u) %lu px\r\n",
           Xstart, Ystart, Xend, Yend, (unsigned long)size);
  }

  // Panel expects big-endian RGB565; LVGL renders little-endian.
  lv_draw_sw_rgb565_swap(color, size);

  Xend = Xend + 1;
  Yend = Yend + 1;
  if (Xend > EXAMPLE_LCD_WIDTH)
    Xend = EXAMPLE_LCD_WIDTH;
  if (Yend > EXAMPLE_LCD_HEIGHT)
    Yend = EXAMPLE_LCD_HEIGHT;

  esp_lcd_panel_draw_bitmap(panel_handle, Xstart, Ystart, Xend, Yend, color);
}

void Backlight_Init()
{
  // AMOLED: no PWM backlight. GPIO5 on this board is the battery LED - never
  // attach LEDC to it. Brightness is MIPI command 0x51 instead.
  Set_Backlight(LCD_Backlight);
}

void Set_Backlight(uint8_t Light)
{
  if (Light > Backlight_MAX)
  {
    printf("Set Backlight parameters in the range of 0 to 100 \r\n");
    return;
  }
  if (io_handle == NULL)
    return;

  LCD_Backlight = Light;

  uint8_t param = (uint8_t)((Light * 255) / 100);

  uint32_t lcd_cmd = 0x51;
  lcd_cmd &= 0xff;
  lcd_cmd <<= 8;
  lcd_cmd |= LCD_OPCODE_WRITE_CMD << 24;

  esp_lcd_panel_io_tx_param(io_handle, lcd_cmd, &param, 1);
}
