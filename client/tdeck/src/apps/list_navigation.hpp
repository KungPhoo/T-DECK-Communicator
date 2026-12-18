#pragma once
#include "../terminal.hpp"
#include <algorithm>

namespace client {

inline bool moveListSelection(uint32_t key, size_t& selected, size_t count, size_t pageRows) {
    const size_t last = count ? count - 1 : 0;
    switch (key) {
    case 8:
        selected = 0;
        return true;
    case ' ':
        selected = std::min(last, selected + pageRows);
        return true;
    case term::previous:
        selected = selected > pageRows ? selected - pageRows : 0;
        return true;
    case 'w':
    case 'W':
    case term::up:
        if (selected) {
            --selected;
        }
        return true;
    case 's':
    case 'S':
    case term::down:
        selected = std::min(last, selected + 1);
        return true;
    default:
        return false;
    }
}

} // namespace client
