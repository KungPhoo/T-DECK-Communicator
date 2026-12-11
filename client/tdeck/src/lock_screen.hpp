#pragma once
#include "terminal.hpp"

enum class LockArt { Normal, Bell, Battery };
constexpr LockArt lockArt(int battery, bool bell) {
    return battery >= 0 && battery < 30 ? LockArt::Battery : bell ? LockArt::Bell : LockArt::Normal;
}

constexpr char32_t lockUnreadGlyph(int unread) {
    return unread != 0 ? U'🔔' : U' ';
}

// Cell (0, 0) is reserved for the unread indicator.
// Read only the visible page. Delaying the wrap until the next character
// keeps a newline following an exactly full row from adding an empty row.
template <class ReadByte>
term::Text readLockScreen(ReadByte readByte) {
    term::Text cells, scalar;
    int x = 1, y = 0;
    bool first      = true;
    bool previousCR = false;
    while (y < term::footer) {
        int b = readByte();
        if (b < 0) {
            break;
        }
        std::string bytes(1, char(b));
        int size = b < 128 ? 1 : b < 224 ? 2
                           : b < 240     ? 3
                                         : 4;
        while (int(bytes.size()) < size) {
            int next = readByte();
            if (next < 0) {
                return { };
            }
            bytes.push_back(char(next));
        }
        if (!term::decode(bytes, scalar)) {
            return { };
        }
        char32_t c = scalar.front();
        if (first && c == 0xfeff) {
            first = false;
            continue;
        }
        first = false;
        if (c == '\r' || c == '\n') {
            if (!(previousCR && c == '\n')) {
                ++y;
                x = 0;
            }
            previousCR = c == '\r';
            continue;
        }
        previousCR = false;
        if (x == term::width) {
            ++y;
            x = 0;
        }
        if (y < term::footer) {
            cells.resize(y * term::width + x, U' ');
            cells.push_back(c < U' ' ? U' ' : c);
            ++x;
            if (cells.size() == term::width * term::footer) {
                break;
            }
        }
    }
    return cells;
}
