#include "basic_impl.h"

char32_t BASIC_TDECK::parseNextUtf8(const char*& utf8){
    if(utf8==nullptr){return 0;}

    constexpr const char32_t bad = 0x2370; // '⍰' Invalid UTF-8 sequence

    char32_t codepoint = 0;
    if (static_cast<unsigned char>(static_cast<unsigned char>(*utf8)) < 0x80) {
        // 1-byte sequence (ASCII)
        codepoint = static_cast<unsigned char>(*utf8);
        ++utf8;
    } else if ((static_cast<unsigned char>(*utf8) & 0xE0) == 0xC0) {
        // 2-byte sequence
        codepoint = static_cast<unsigned char>(*utf8) & 0x1F;
        ++utf8;
        if ((static_cast<unsigned char>(*utf8) & 0xC0) != 0x80) {
            return bad;
        } 
        codepoint = (codepoint << 6) | (static_cast<unsigned char>(*utf8) & 0x3F);
        ++utf8;
    } else if ((static_cast<unsigned char>(*utf8) & 0xF0) == 0xE0) {
        // 3-byte sequence
        codepoint = static_cast<unsigned char>(*utf8) & 0x0F;
        ++utf8;
        for (int i = 0; i < 2; ++i) {
            if ((static_cast<unsigned char>(*utf8) & 0xC0) != 0x80) {
                return bad;
            } 
            codepoint = (codepoint << 6) | (static_cast<unsigned char>(*utf8) & 0x3F);
            ++utf8;
        }
    } else if ((static_cast<unsigned char>(*utf8) & 0xF8) == 0xF0) {
        // 4-byte sequence
        codepoint = static_cast<unsigned char>(*utf8) & 0x07;
        ++utf8;
        for (int i = 0; i < 3; ++i) {
            if ((static_cast<unsigned char>(*utf8) & 0xC0) != 0x80) {
                return bad;
            } 
            codepoint = (codepoint << 6) | (static_cast<unsigned char>(*utf8) & 0x3F);
            ++utf8;
        }
    } else {
        if (*utf8 != '\0') {
            ++utf8;
        }
        return bad;
    }
    return codepoint;
}

