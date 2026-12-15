#pragma once
#include <lvgl.h>
#include "fab_rule_icon_pixels.h"

namespace fab {
namespace {
constexpr lv_image_dsc_t rule_icon_image(const uint8_t *pixels) {
    lv_image_dsc_t image{};
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_ARGB8888;
    image.header.w = RULE_ICON_SIZE;
    image.header.h = RULE_ICON_SIZE;
    image.header.stride = RULE_ICON_SIZE * 4;
    image.data_size = sizeof(rule_icon_pixels[0]);
    image.data = pixels;
    return image;
}

constexpr lv_image_dsc_t rule_icon_images[] = {
    rule_icon_image(rule_icon_pixels[0]), rule_icon_image(rule_icon_pixels[1]),
    rule_icon_image(rule_icon_pixels[2]), rule_icon_image(rule_icon_pixels[3]),
    rule_icon_image(rule_icon_pixels[4]), rule_icon_image(rule_icon_pixels[5]),
};

bool rule_icon_glyph(const lv_font_t *, lv_font_glyph_dsc_t *glyph, uint32_t codepoint, uint32_t) {
    constexpr uint32_t first = 0xE000;
    constexpr size_t count = sizeof(rule_icon_images) / sizeof(rule_icon_images[0]);
    if (codepoint < first || codepoint - first >= count) return false;
    *glyph = {};
    glyph->adv_w = RULE_ICON_SIZE + 2;
    glyph->box_w = RULE_ICON_SIZE;
    glyph->box_h = RULE_ICON_SIZE;
    glyph->ofs_x = 1;
    glyph->ofs_y = -2;
    glyph->format = LV_FONT_GLYPH_FORMAT_IMAGE;
    glyph->gid.src = &rule_icon_images[codepoint - first];
    return true;
}

const void *rule_icon_source(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *) {
    return glyph->gid.src;
}

const lv_font_t rule_icon_font = [] {
    lv_font_t font{};
    font.get_glyph_dsc = rule_icon_glyph;
    font.get_glyph_bitmap = rule_icon_source;
    font.line_height = lv_font_montserrat_16.line_height;
    font.base_line = lv_font_montserrat_16.base_line;
    return font;
}();

const lv_font_t token_rules_font = [] {
    auto font = lv_font_montserrat_16;
    font.fallback = &rule_icon_font;
    return font;
}();
}
}
