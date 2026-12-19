#include "basic_impl.h"
#ifdef ARDUINO
#include <Arduino.h>
#endif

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
int BASIC_TDECK::fre() {
#ifdef ARDUINO
    return ESP.getFreeHeap();
#else
    return BASIC_OS::fre();
#endif
}

bool BASIC_TDECK::recallLine(term::Editor& editor) {
    if (!BASIC::basicDirectMode() || editor.text.empty() || editor.cursor != editor.text.size()) {
        return false;
    }
    int number = 0;
    for (char32_t digit : editor.text) {
        if (digit < U'0' || digit > U'9') {
            return false;
        }
        number = number * 10 + (digit - U'0');
        if (number > 63999) {
            return false;
        }
    }
    const auto source = BASIC::basicProgramLine(number);
    term::Text line;
    if (source.empty() || !term::decode(std::string(source), line)
        || editor.text.size() + 1 + line.size() > 1048576) {
        return false;
    }
    editor.text += U' ';
    editor.cursor = editor.text.size();
    editor.text += line;
    return true;
}

void BASIC_TDECK::newline() {
    column = 0;
    if (row + 1 < rows) {
        ++row;
    } else {
        // scroll
        char32_t* recycled = lines[0];
        for (size_t i = 1; i < rows; ++i) {
            lines[i - 1] = lines[i];
        }
        lines[rows - 1] = recycled;
        std::fill_n(recycled, term::width, U' ');

        changed = true;
    }
}
void BASIC_TDECK::clearScreen() {
    row    = 0;
    column = 0;
    for (size_t y = 0; y < rows; ++y) {
        std::fill_n(lines[y], term::width, U' ');
    }
}

void BASIC_TDECK::print(const char* text) {
    while (auto c = parseNextUtf8(text)) {
        if (c == '\n') {
            newline();
        } else if (c == '\r') {
            column = 0;
        } else if (c == '\f') {
            clearScreen();
        }else if (c == 0x13){
            column = 0; row=0; // PETSCII home
        } else /* if (c >= 32 && !(c >= 127 && c < 160)) */ {
            if (column >= term::width) {
                newline();
            }

            lines[row][column++] = c;
            // int pr = top + row;
            // if (pr < rows) {
            //     screen[pr][column++] = c;
            // }
            changed = true;
        }
    }
}
