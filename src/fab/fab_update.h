#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
namespace fab {
constexpr const char OTA_BOARD_MARKER[] = "FAB-PUCK-185B-v2";
inline bool valid_application_header(const uint8_t *data,size_t size) {
    if(size<36 || data[0]!=0xE9 || data[12]!=9 || data[13]!=0)return false;
    // An application descriptor follows the first segment header. A merged
    // factory image or bootloader does not have this magic at byte 32.
    return data[32]==0x32 && data[33]==0x54 && data[34]==0xCD && data[35]==0xAB;
}
class BoardMarkerCheck {
public:
    void reset() {matched=0;found=false;}
    void feed(const uint8_t *bytes,size_t count) {
        for(size_t i=0;i<count && !found;++i) {
            if(bytes[i]==static_cast<uint8_t>(OTA_BOARD_MARKER[matched]))++matched;
            else matched=bytes[i]==OTA_BOARD_MARKER[0]?1:0;
            if(matched==strlen(OTA_BOARD_MARKER))found=true;
        }
    }
    bool valid()const{return found;}
private: size_t matched=0;bool found=false;
};
}
