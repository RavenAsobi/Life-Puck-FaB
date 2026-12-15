#pragma once
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>
namespace fab {
void art_init();
unsigned art_failures();
void art_path(char *path, size_t size, uint32_t id, unsigned variant);
unsigned art_variants(uint32_t id);
unsigned art_variant(uint32_t id);
bool art_select(uint32_t id, unsigned variant);
const lv_image_dsc_t *art_image(const uint32_t *ids, unsigned count, int preview = -1);
void art_release();
unsigned art_sector(unsigned count, int x, int y);
}
