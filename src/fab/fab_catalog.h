#pragma once
#include <stddef.h>
#include <stdint.h>

namespace fab {
struct TokenDefinition {
    uint32_t id;
    const char *name;
    const char *type;
    const char *power;
    const char *defense;
    const char *health;
    bool created_card = false;
    const char *rules = "";
};
extern const TokenDefinition token_catalog[];
extern const size_t token_catalog_size;
const TokenDefinition *find_token(uint32_t id);
}
