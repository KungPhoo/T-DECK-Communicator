#include "basic_impl.h"
#include "board.hpp"

char32_t BASIC_TDECK::parseNextUtf8(const char*& text) {
    if (!text || !*text) {
        return 0;
    }
    unsigned first = static_cast<unsigned char>(*text++);
    if (first < 128) {
        return first;
    }
    constexpr char32_t invalid = 0x2370;
    if (first < 0xc2 || first > 0xf4) {
        return invalid;
    }
    int count      = first < 0xe0 ? 1 : first < 0xf0 ? 2
                                                     : 3;
    char32_t value = first & (0x7f >> (count + 1));
    for (int i = 0; i < count; ++i) {
        unsigned byte = static_cast<unsigned char>(*text);
        if ((byte & 0xc0) != 0x80) {
            return invalid;
        }
        ++text;
        value = (value << 6) | (byte & 63);
    }
    if ((count == 2 && value < 0x800) || (count == 3 && value < 0x10000) || (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff) {
        return invalid;
    }
    return value;
}
int BASIC_TDECK::fre() { return ESP.getFreeHeap(); }


void BASIC_TDECK::newline() {
    column = 0;
    if (row + 1 < rows) {
        ++row;
    } else {
        screen[top].fill(0);
        top     = (top + 1) % rows;
        changed = true;
    }
}

void BASIC_TDECK::print(const char* text) {
    while (auto c = parseNextUtf8(text)) {
        if (c == '\n') {
            newline();
        } else /* if (c >= 32 && !(c >= 127 && c < 160)) */ {
            if (column >= term::width) {
                newline();
            }
            int pr = top + row;
            if (pr < rows) {
                screen[pr][column++] = c;
            }
            changed = true;
        }
    }
}
