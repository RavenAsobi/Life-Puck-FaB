#if defined(BOARD_1_85B) || defined(FAB_HOST_TEST)
#include "fab_assets.h"
#include "fab_catalog.h"
#include "fab_platform.h"
#include <src/libs/tjpgd/tjpgd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <vector>
#ifndef FAB_HOST_TEST
#include <esp_heap_caps.h>
#endif
namespace fab {
namespace {
struct ArtworkChoices { uint32_t id; unsigned count, selected; };
std::vector<ArtworkChoices> choices;
#ifdef FAB_HOST_TEST
constexpr char ART_DIRECTORY[] = "data/tokens";
#else
constexpr char ART_DIRECTORY[] = "/littlefs/tokens";
#endif
ArtworkChoices *choices_for(uint32_t id) {
    for (auto &entry : choices) if (entry.id == id) return &entry;
    return nullptr;
}
struct ArtworkFrame {
    uint16_t *pixels;
    lv_image_dsc_t descriptor;
    unsigned count;
    uint32_t ids[4];
    unsigned variants[4];
};
ArtworkFrame frames[2]{};
unsigned failures = 0;
void *jpeg_work = nullptr;
uint16_t *source = nullptr;
// Inclusive bounds within the 360px circle for art_sector(2, 3, 4).
// Precomputed once so a cold display never needs a full bounds scan.
struct Bounds { int left[4], right[4], top[4], bottom[4]; };
constexpr Bounds layouts[] = {
    {{180,0},        {359,179},         {0,0},         {359,359}},
    {{180,24,0},     {359,335,179},     {0,180,0},     {269,359,269}},
    {{180,180,0,0},  {359,359,179,179}, {0,180,180,0}, {179,359,359,179}}
};
ArtworkFrame *displayed_frame = nullptr;
struct Decode { FILE *file; uint16_t *output; };
void *art_alloc(size_t size) {
#ifdef FAB_HOST_TEST
    return malloc(size);
#else
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
}
size_t read_jpeg(JDEC *decoder, uint8_t *buffer, size_t count) {
    auto *context = static_cast<Decode *>(decoder->device);
    if (buffer) return fread(buffer, 1, count, context->file);
    return fseek(context->file, count, SEEK_CUR) == 0 ? count : 0;
}
int write_jpeg(JDEC *decoder, void *bitmap, JRECT *area) {
    auto *context = static_cast<Decode *>(decoder->device);
    // LVGL's TJpgDec emits B, G, R bytes for its RGB888 color format.
    const auto *bgr = static_cast<const uint8_t *>(bitmap);
    for (unsigned y = area->top; y <= area->bottom; ++y)
        for (unsigned x = area->left; x <= area->right; ++x) {
            context->output[y * 360 + x] = ((bgr[2] & 0xF8) << 8) | ((bgr[1] & 0xFC) << 3) | (bgr[0] >> 3);
            bgr += 3;
        }
    return 1;
}
FILE *open_art(uint32_t id, unsigned variant) {
#ifdef FAB_HOST_TEST
    char path[64] = "data";
#else
    char path[64] = "/littlefs";
#endif
    size_t prefix = strlen(path);
    art_path(path + prefix, sizeof(path) - prefix, id, variant);
    return fopen(path, "rb");
}
bool decode(uint32_t id, unsigned variant, uint16_t *output) {
    FILE *file = open_art(id, variant);
    if (!file) return false;
    if (!jpeg_work) jpeg_work = malloc(4096);
    void *work = jpeg_work;
    if (!work) { fclose(file); return false; }
    Decode context{file, output}; JDEC decoder{};
    JRESULT result = jd_prepare(&decoder, read_jpeg, work, 4096, &context);
    bool ok = result == JDR_OK && decoder.width == 360 && decoder.height == 360;
    if (ok) ok = jd_decomp(&decoder, write_jpeg, 0) == JDR_OK;
    fclose(file); return ok;
}
bool load_art(uint32_t id, unsigned variant, uint16_t *output) {
    const auto *token = find_token(id);
    if (!token) return false;
    if (decode(id, variant, output)) return true;
    ++failures;
    if (variant) {
        if (decode(id, 0, output)) return true;
        ++failures;
    }
    // Keep entries usable before artwork is installed, including in split views.
    const uint16_t base = token->created_card ? 0x1949 : 0x21A8;
    const uint16_t ring = token->created_card ? 0x32CF : 0x3B2C;
    for (int y = 0; y < 360; ++y) for (int x = 0; x < 360; ++x) {
        const int dx = x - 180, dy = y - 180;
        const int radius_squared = dx * dx + dy * dy;
        output[y * 360 + x] = radius_squared >= 128 * 128 && radius_squared <= 130 * 130
                               ? ring : base;
    }
    return true;
}
}

void art_path(char *path, size_t size, uint32_t id, unsigned variant) {
    if (variant) snprintf(path, size, "/tokens/%08lX-%02u.jpg", (unsigned long)id, variant);
    else snprintf(path, size, "/tokens/%08lX.jpg", (unsigned long)id);
}
void art_init() {
    art_release();
    choices.clear();
    auto *directory = opendir(ART_DIRECTORY);
    if (!directory) return;
    while (const auto *file = readdir(directory)) {
        if (strlen(file->d_name) != 15) continue;
        unsigned long id;
        unsigned variant;
        int consumed = 0;
        if (sscanf(file->d_name, "%8lx-%2u.jpg%n", &id, &variant, &consumed) != 2 ||
            consumed != 15 || !variant || variant > 99 || !find_token(id)) continue;
        auto *entry = choices_for(id);
        if (!entry) choices.push_back({uint32_t(id), variant + 1, 0});
        else if (entry->count <= variant) entry->count = variant + 1;
    }
    closedir(directory);
    for (auto &entry : choices) {
        unsigned saved = platform_load_token_art(entry.id);
        if (saved < entry.count) entry.selected = saved;
    }
}
unsigned art_variants(uint32_t id) {
    const auto *entry = choices_for(id);
    return entry ? entry->count : 1;
}
unsigned art_variant(uint32_t id) {
    const auto *entry = choices_for(id);
    return entry ? entry->selected : 0;
}
bool art_select(uint32_t id, unsigned variant) {
    auto *entry = choices_for(id);
    if (!entry || variant >= entry->count) return false;
    if (variant != entry->selected && !platform_save_token_art(id, variant)) return false;
    entry->selected = variant;
    return true;
}
unsigned art_sector(unsigned count, int x, int y) {
    int dx = 2 * x - 359, dy = 2 * y - 359;
    if (count <= 1) return 0;
    if (count == 2) return dx >= 0 ? 0 : 1;
    if (count == 3) {
        if (dx >= 0 && dy * 1000 <= dx * 577) return 0;
        if (dy * 1000 >= abs(dx) * 577) return 1;
        return 2;
    }
    return dy < 0 ? (dx >= 0 ? 0 : 3) : (dx >= 0 ? 1 : 2);
}
unsigned art_failures() { return failures; }
void art_release() {
    free(source); source = nullptr;
    free(jpeg_work); jpeg_work = nullptr;
    for (auto &frame : frames) {
        free(frame.pixels);
        frame = {};
    }
    displayed_frame = nullptr;
}
const lv_image_dsc_t *art_image(const uint32_t *ids, unsigned count, int preview) {
    if (!ids || !count || count > 4) return nullptr;
    unsigned variants[4]{};
    for (unsigned i=0; i<count; ++i)
        variants[i] = count==1 && preview>=0 ? unsigned(preview) : art_variant(ids[i]);
    for (auto &cached : frames) {
        if (cached.count == count && !memcmp(cached.ids, ids, count*sizeof(*ids)) &&
            !memcmp(cached.variants, variants, sizeof(variants))) {
            displayed_frame = &cached;
            return &cached.descriptor;
        }
    }
    // Decode off-screen so the image object can keep its old buffer until the new one is ready.
    auto &frame = frames[displayed_frame == &frames[0] ? 1 : 0];
    if (!frame.pixels) frame.pixels = static_cast<uint16_t *>(art_alloc(360 * 360 * 2));
    auto *pixels = frame.pixels;
    if (!pixels) { ++failures; return nullptr; }
    frame.count = 0;
    if (count == 1) {
        if (!load_art(ids[0], variants[0], pixels)) return nullptr;
    } else {
        if (!source) source = static_cast<uint16_t *>(art_alloc(360 * 360 * 2));
        if (!source) { ++failures; return nullptr; }
        memset(pixels, 0, 360 * 360 * 2);
        auto &layout = layouts[count-2];
        auto &left=layout.left, &right=layout.right, &top=layout.top, &bottom=layout.bottom;
        for (unsigned i = 0; i < count; ++i) {
            bool available = load_art(ids[i], variants[i], source);
            int width=right[i]-left[i]+1, height=bottom[i]-top[i]+1;
            int size=width > height ? width : height;
            for (int y=top[i]; y<=bottom[i]; ++y) for (int x=left[i]; x<=right[i]; ++x) {
                if (art_sector(count,x,y) != i) continue;
                int sx=(2*x-left[i]-right[i])*180/size+180, sy=(2*y-top[i]-bottom[i])*180/size+180;
                if (sx<0) sx=0; if(sx>359)sx=359; if(sy<0)sy=0; if(sy>359)sy=359;
                pixels[y*360+x] = available ? source[sy*360+sx] : 0x2104;
                if ((count==2 || count==4) && abs(x-180)<2) pixels[y*360+x]=0;
                if (count==4 && abs(y-180)<2) pixels[y*360+x]=0;
                if (count==3 && ((x==180 && y<180) || (y>=180 && abs(abs(2*x-359)*577-(2*y-359)*1000)<1800))) pixels[y*360+x]=0;
            }
        }
    }
    frame.count = count;
    memcpy(frame.ids, ids, count*sizeof(*ids));
    memcpy(frame.variants, variants, sizeof(variants));
    auto &descriptor = frame.descriptor;
    descriptor.header.magic=LV_IMAGE_HEADER_MAGIC;
    descriptor.header.cf=LV_COLOR_FORMAT_RGB565;
    descriptor.header.w=descriptor.header.h=360; descriptor.header.stride=720;
    descriptor.data_size=360*360*2; descriptor.data=reinterpret_cast<const uint8_t *>(pixels);
    displayed_frame = &frame;
    return &descriptor;
}
}
#endif
