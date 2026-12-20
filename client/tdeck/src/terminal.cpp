#include "terminal.hpp"
#include <cctype>
namespace term {

std::string inv(const char* str) {
    return std::string(term::inverseVideo) + str + term::inverseVideo;
}
std::string inv(char c) {
    return std::string(term::inverseVideo) + std::string(1, c) + term::inverseVideo;
}

bool decode(const std::string& s, Text& out) {
    out.clear();
    for (size_t i = 0; i < s.size();) {
        unsigned c = (uint8_t)s[i++];
        unsigned n = 0, floor = 0;
        if (c >= 128) {
            if (c >= 0xc2 && c <= 0xdf) {
                n     = 1;
                floor = 128;
                c &= 31;
            } else if (c >= 0xe0 && c <= 0xef) {
                n     = 2;
                floor = 2048;
                c &= 15;
            } else if (c >= 0xf0 && c <= 0xf4) {
                n     = 3;
                floor = 65536;
                c &= 7;
            } else {
                return false;
            }
            while (n--) {
                if (i == s.size() || ((uint8_t)s[i] & 192) != 128) {
                    return false;
                }
                c = (c << 6) | ((uint8_t)s[i++] & 63);
            }
            if (c < floor || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) {
                return false;
            }
        }
        out.push_back(c);
    }
    return true;
}
std::string encode(const Text& t) {
    std::string out;
    for (unsigned c : t) {
        if (c < 128) {
            out += char(c);
        } else {
            unsigned n = c < 2048 ? 1 : c < 65536 ? 2
                                                  : 3;
            out += char((n == 1 ? 192 : n == 2 ? 224
                                               : 240)
                        | (c >> (6 * n)));
            while (n--) {
                out += char(128 | ((c >> (6 * n)) & 63));
            }
        }
    }
    return out;
}
static std::string quote(const std::string& s) {
    std::string result;
    const char hex[] = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            result += char(c);
        } else {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}
std::string form(const Fields& f) {
    std::string out;
    for (auto& kv : f) {
        if (!out.empty()) {
            out += '&';
        }
        out += quote(kv.first) + "=" + quote(kv.second);
    }
    return out;
}
bool Page::parse(const std::string& s) {
    Page next;
    next.textSize = textSize;
    if (s.empty() || s.size() > 131072) {
        return false;
    }
    for (size_t i = 0; i < s.size();) {
        size_t end = s.find('\x1d', i);
        if (end == s.npos || end == i || end - i > 131072 || next.records.size() >= 2048) {
            return false;
        }
        Record r { s[i++], { } };
        while (i < end) {
            if (s[i++] != '\t' || r.args.size() >= width) {
                return false;
            }
            size_t j = s.find_first_of("\t\x1d", i);
            r.args.push_back(s.substr(i, j - i));
            Text checked;
            if (!decode(r.args.back(), checked)) {
                return false;
            }
            i = j;
        }
        i            = end + 1;
        size_t count = r.args.size();
        switch (r.op) {
        case 'T':
        case 'g':
            if (count != 1) {
                return false;
            }
            break;
        case '>':
        case 'n':
        case '-':
            if (count) {
                return false;
            }
            break;
        case 'c':
            if (!count) {
                return false;
            }
            break;
        case 's':
        case 'a':
        case 'h':
            if (count != 2) {
                return false;
            }
            break;
        case 'b':
        case 't':
        case 'd':
        case 'I':
        case 'i':
            if (count != 3) {
                return false;
            }
            break;
        default:
            return false;
        }
        if (r.op == 'h') {
            next.values[r.args[0]] = r.args[1];
        }
        if (count == 3 && r.op != 'c' && (r.op != 'b' || (!r.args[2].empty() && r.args[2] != "0"))) {
            next.values[r.args[1]] = r.op == 'b' ? "1" : r.args[2];
        }
        next.records.push_back(std::move(r));
    }
    next.layout();
    *this = std::move(next);
    return true;
}
static Text utf(const std::string& s) {
    Text t;
    decode(s, t);
    return t;
}


void Page::layout() {
    const int width = textSize.columns(), height = textSize.rows();
    cells.clear();
    controls.clear();
    shortcutOffset = -1;
    clipped = false;
    int x = 0, y = 0, indent = 0;
    bool group = false;
    auto groupSides = [&]() { return group && !textSize.large; };
    auto first = [&]() { return groupSides() ? 1 : 0; };
    auto limit = [&]() { return groupSides() ? width - 1 : width; };
    auto row   = [&]() {
        if (y >= maxRows - 1) {
            clipped = true;
            return false;
        }
        if (cells.size() < size_t((y + 1) * width)) {
            cells.resize((y + 1) * width, U' ');
            if (groupSides()) {
                cells[y * width]             = U'│';
                cells[y * width + width - 1] = U'│';
            }
        }
        return true;
    };
    auto nl = [&]() {
        row();
        ++y;
        x = first() + indent;
    };
    auto put = [&](char32_t c) {
        if (x >= limit()) {
            nl();
        }
        if (row()) {
            cells[y * width + x++] = c;
        }
    };
    auto closeGroup = [&]() {
        if (!group) {
            return;
        }
        if (x > first()) {
            nl();
        }
        group = false;
        x     = 0;
        put(U'└');
        while (x < width - 1 && !clipped) {
            put(U'─');
        }
        put(U'┘');
        nl();
    };
    auto write = [&](const Text& t) {
        for (size_t i = 0; i < t.size() && !clipped; i++) {
            if (t[i] == '\n') {
                nl();
                continue;
            }
            if ((i == 0 || t[i - 1] == ' ') && t[i] != ' ' && x > first() + indent) {
                size_t len = 0;
                while (i + len < t.size() && t[i + len] > 32 && len < size_t(limit())) {
                    ++len;
                }
                if (len <= size_t(limit() - first() - indent) && x + int(len) > limit()) {
                    nl();
                }
            }
            put(t[i] < 32 ? ' ' : t[i]);
        }
    };
    for (size_t i = 0; i < records.size() && !clipped; ++i) {
        auto& r = records[i];
        auto& a = r.args;
        switch (r.op) {
        case 'h':
            break;
        case 'T':
            write(utf(a[0]));
            break;
        case 's':
            write(utf("[" + a[0] + "/" + a[1] + "]"));
            break;
        case 'g': {
            indent = 0;
            closeGroup();
            if (x) {
                nl();
            }
            Text title = utf(a[0]);
            put(U'╒');
            for (auto c : title) {
                if (x >= width - 1) {
                    break;
                }
                put(c >= 'a' && c <= 'z' ? c - 32 : c);
            }
            while (x < width - 1 && !clipped) {
                put(U'═');
            }
            put(U'╕');
            group = true;
            nl();
            break;
        }
        case '>':
            if (x > first()) {
                nl();
            }
            put(U'•');
            put(' ');
            indent = 2;
            break;
        case 'c': {
            if (x > first()) {
                nl();
            }
            if (textSize.large) {
                for (size_t column = 0; column < a.size(); ++column) {
                    if (column) {
                        write(U" | ");
                    }
                    write(utf(a[column]));
                }
                nl();
                break;
            }
            const int available = limit() - first() - 1;
            const size_t count  = std::min(a.size(), size_t(available / 2));
            const auto boundary = [&](char32_t l, char32_t join, char32_t r) {
                put(l);
                for (size_t k = 0; k < count && !clipped; ++k) {
                    int end = first() + 1 + (k + 1) * available / count;
                    while (x < end - 1 && !clipped) {
                        put(U'─');
                    }
                    put(k + 1 == count ? r : join);
                }
                nl();
            };
            bool shared = i > 0 && records[i - 1].op == 'c' && records[i - 1].args.size() == a.size();
            if (shared) {
                boundary(U'├', U'┼', U'┤');
            } else {
                boundary(U'╭', U'┬', U'╮');
            }
            put(U'│');
            for (size_t k = 0; k < count && !clipped; ++k) {
                int end = first() + 1 + (k + 1) * available / count;
                Text t  = utf(a[k]);
                for (auto c : t) {
                    if (x >= end - 1) {
                        break;
                    }
                    put(c < 32 ? ' ' : c);
                }
                while (x < end - 1 && !clipped) {
                    put(' ');
                }
                put(U'│');
            }
            nl();
            if (i + 1 == records.size() || records[i + 1].op != 'c' || records[i + 1].args.size() != a.size()) {
                boundary(U'╰', U'┴', U'╯');
            }
            break;
        }
        case 'n':
            indent = 0;
            nl();
            break;
        case '-':
            if (x > first()) {
                nl();
            }
            while (x < limit() && !clipped) {
                put(U'━');
            }
            break;
        default: { // input
            bool button = r.op == 'a', box = r.op == 'b';
            // Every control in a screenful needs a distinct keyboard shortcut.
            constexpr size_t keyCount = sizeof(shortcuts) - 1;
            if (controls.size() >= keyCount) {
                int earliestRow = controls[controls.size() - keyCount].row + height;
                while (y < earliestRow && !clipped) {
                    nl();
                }
            }
            Text label = utf(a[button ? 1 : 0]);
            // Some menu labels begin with an icon, followed by the name.
            auto firstLetter = std::find_if(label.begin(), label.end(), [](char32_t c) {
                return (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z');
            });
            const char initial = firstLetter == label.end() ? 0
                : static_cast<char>(std::toupper(static_cast<unsigned char>(*firstLetter)));
            if (textSize.large && button) {
                indent = 0;
                if (x > first()) {
                    nl();
                }
                bool firstPart = true;
                size_t pos = 0;
                do {
                    if (!row()) {
                        break;
                    }
                    if (!firstPart) {
                        put(U' ');
                        put(U' ');
                    }
                    const int start = x;
                    put(U'🯩');
                    const int keyAt = x;
                    if (firstPart) {
                        put(U'*' | inverse);
                    }
                    // Reserve the closing half-circle on every wrapped row.
                    size_t end = std::min(label.size(), pos + size_t(limit() - x - 1));
                    if (end < label.size() && label[end] != U' ') {
                        const auto space = label.rfind(U' ', end);
                        if (space != Text::npos && space > pos) {
                            end = space;
                        }
                    }
                    for (; pos < end; ++pos) {
                        put((label[pos] < U' ' ? U' ' : label[pos]) | inverse);
                    }
                    put(U'🯫');
                    if (firstPart) {
                        controls.push_back({ i, y, start, keyAt, x - start, initial });
                        firstPart = false;
                    }
                    while (pos < label.size() && label[pos] == U' ') {
                        ++pos;
                    }
                    if (pos < label.size()) {
                        nl();
                    }
                } while (pos < label.size() && !clipped);
                break;
            }
            if (!button) {
                write(label);
                put(U':');
                if (textSize.large) {
                    indent = 0;
                    nl();
                }
                int minSpace = (textSize.large ? 0 : 12) + first() + indent;
                if (x < minSpace) {
                    x = minSpace;
                }
            }
            int capacity = limit() - first() - indent; // full container line width
            // length of input stripe
            int len = (button)
                        ? std::min(capacity, int(label.size()) + 3)
                        : std::max(6, capacity - x);

            if (box) {
                len = 3;
            }

            const bool afterButton = button && !controls.empty() && records[controls.back().record].op == 'a'
                                  && controls.back().row == y && controls.back().x + controls.back().length == x;
            if (x + len + int(afterButton) > limit()) {
                nl();
            } else if (afterButton) {
                put(' ');
            }
            if (!row()) {
                break;
            }
            int start = x;
            if (button) {
                put(U'🯩');
            }

            // placeholder for navigation key. Inverse bit gets kept
            int keyAt = x;
            put(button ? '*' : U'*' | inverse);

            if (button) {
                for (char32_t c : label) {
                    if (x >= start + len - (button ? 1 : 0)) {
                        break;
                    }
                    if (button) {
                        c |= inverse;
                    } // inverse_buttons
                    put(c < 32 ? ' ' : c);
                }
                if (button) {
                    put(U'🯫');
                }
            } else if (box) {
                put(values.count(a[1]) ? U'▣' : U'□');
            } else {
                put(U'▒');
                auto it = values.find(a[1]);
                if (it != values.end()) {
                    for (char32_t c : utf(it->second)) {
                        if (x >= limit() - 1) {
                            break;
                        }
                        put(a[1].find("password") != a[1].npos
                                ? '*'
                            : c < 32 ? ' '
                                     : c);
                    }
                }
                while (x < limit() && !clipped) {
                    put(U'▒');
                }
            }
            controls.push_back({ i, y, start, keyAt, x - start, initial });
            break;
        }
        }
    }
    closeGroup();
    if (clipped) {
        auto msg = U"[Page truncated]";
        cells.resize(maxRows * width, ' ');
        std::copy_n(msg, std::min(size_t(width), std::char_traits<char32_t>::length(msg)),
                    cells.end() - width);
    }
    offset = std::min(offset, lastOffset());
}
int Page::lastOffset() const {
    return std::max(0, int(cells.size() / textSize.columns()) - textSize.rows());
}
void Page::scroll(int d) {
    const int height = textSize.rows();
    int last = lastOffset();
    offset   = d > 0 ? (offset == last ? 0 : std::min(offset + height, last))
                     : (offset == 0 ? last : std::max(0, offset - height));
}
int Page::hit(int x, int y) const {
    for (auto& c : controls) {
        if (c.row == offset + y && x >= c.x && x < c.x + c.length) {
            return c.record;
        }
    }
    return -1;
}
void Page::updateShortcuts() const {
    if (shortcutOffset == offset) {
        return;
    }
    shortcutOffset = offset;
    auto first = std::lower_bound(controls.begin(), controls.end(), offset,
                                  [](const Control& c, int row) { return c.row < row; });
    firstShortcut = first - controls.begin();
    visibleShortcuts = 0;
    std::array<bool, sizeof(shortcuts) - 1> used { };
    size_t fallback = 0;
    for (auto it = first; it != controls.end() && it->row < offset + textSize.rows() && visibleShortcuts < visibleKeys.size(); ++it) {
        auto end = shortcuts + used.size();
        auto preferred = std::find(shortcuts, end, it->initial);
        size_t slot = preferred - shortcuts;
        if (preferred == end || used[slot]) {
            while (used[fallback]) {
                ++fallback;
            }
            slot = fallback;
        }
        used[slot] = true;
        visibleKeys[visibleShortcuts++] = shortcuts[slot];
    }
}
int Page::shortcut(char k) const {
    updateShortcuts();
    for (size_t n = 0; n < visibleShortcuts; ++n) {
        if (visibleKeys[n] == k) {
            return controls[firstShortcut + n].record;
        }
    }
    return -1;
}
char32_t Page::cell(int x, int y) const {
    if (x < 0 || x >= textSize.columns() || y < 0 || y >= textSize.rows()) {
        return U' ';
    }
    auto index = (offset + y) * textSize.columns() + x;
    if (index < 0 || size_t(index) >= cells.size()) {
        return ' ';
    }
    const auto value = cells[index];
    if ((value & ~inverse) != U'*') {
        return value;
    }
    updateShortcuts();
    for (size_t n = 0; n < visibleShortcuts; ++n) {
        const auto& c = controls[firstShortcut + n];
        if (c.row > offset + y) {
            break;
        }
        if (c.row == offset + y && c.keyX == x) {
            return (value & inverse) | visibleKeys[n];
        }
    }
    return value;
}
uint32_t Keyboard::press(unsigned k, InputMode mode) {
    if (k == 21 && mode != InputMode::Normal) {
        const uint32_t enter = sym ? ok : '\r';
        untoggleAllKeys();
        altlock = false;
        return enter;
    }
    const bool numberLayer = alt != (mode == InputMode::BasicNumber);
    if (k == 31 || k == 35) {
        shift = !shift;
        return 0;
    }
    if (k == 30) {
        if (!alt) {
            alt = true;
        } else {
            if (altlock) {
                altlock = false;
                alt     = false;
            } else{
                altlock = true;
            }
        }
        sym = false;
    } else if (k == 32) {
        sym = !sym;
    } else if (k == 34 && !numberLayer) {
        mic = !mic;
        return 0;
    }
    if (k == 30 || k == 32) {
        if (k == 32 && alt && sym) {
            alt = sym = shift = mic = false;
            return picker;
        }
        return 0;
    }
    if (!k || k > 35) {
        return 0;
    }
    static const Text normal = U" poiuytrewq\blkjhgfdsa\r$mnbvcxz  ";
    static const Text digits = U" @+-_)(321#\b\"';:/654*= .,!?987";
    uint32_t c               = k < normal.size() ? normal[k] : 0;
    if (k == 33) {
        c = 32;
    }
    if (german) {
        if (c == 'y') {
            c = 'z';
        } else if (c == 'z') {
            c = 'y';
        } else if (c == '$') {
            c = U'€';
        }
    }
    if (k == 21 && alt) {
        c = lock;
    } else if (k == 33 && shift) {
        c = previous;
    } else if (k == 11 && sym) {
        c = 27;
    } else if (k == 21 && sym) {
        c = ok;
    } else if (k == 11 && shift) {
        c = insertSpace;
    } else if (k == 21 && shift) {
        c = insertLine;
    } else if (sym) {
        c = c == 'w' ? up
          : c == 'a' ? left
          : c == 's' ? down
          : c == 'd' ? right
                     : 0;
    } else if (numberLayer && shift) {
        static constexpr char32_t table[] = {
            0, U'§', '&', '|', 0, ']', '[', U'³', U'²', 0,
            U'°', 0, '`', U'´', U'✓', '%', '\\', 0, 0, '~',
            U'^', 0, 0, 0, U'✗', '}', '{', U'=', '>', '<'
        };
        c = k < sizeof(table) / sizeof(table[0]) ? table[k] : 0;
    } else if (numberLayer) {
        c = k == 33           ? ' '
          : k == 34           ? '0'
          : k == 22           ? mute
          : k < digits.size() ? digits[k]
                              : 0;
    } else if (mic /* && german */) {
        c = c == 'q' ? '@'
          : c == 'u' ? (shift ? U'Ü' : U'ü')
          : c == 'o' ? (shift ? U'Ö' : U'ö')
          : c == 'a' ? (shift ? U'Ä' : U'ä')
          : c == 's' ? U'ß'
                     : 0;
    } else if (shift && c >= 'a' && c <= 'z') {
        c -= 32;
    }
    // = sym // sym stays to quicky use cursor keys
    shift = mic = false;
    if(!altlock){alt=false;}
    return c;
}
void Keyboard::untoggleAllKeys() {
    sym   = false;
    alt   = false;
    shift = false;
    mic   = false;
}
size_t Editor::rowEnd(size_t start) const {
    size_t end = start;
    while (end < text.size() && end - start < size_t(textSize.columns())) {
        if (text[end++] == '\n') {
            break;
        }
    }
    return end;
}
Editor::Location Editor::location(size_t index) const {
    Location loc;
    for (size_t i = 0; i < index && i < text.size(); ++i) {
        if (text[i] == '\n' || i + 1 - loc.start == size_t(textSize.columns())) {
            loc.start = i + 1;
            ++loc.row;
        }
    }
    return loc;
}
size_t Editor::rowStart(size_t row) const {
    size_t start = 0;
    while (row-- && start < text.size()) {
        start = rowEnd(start);
    }
    return start;
}
void Editor::position(size_t row, size_t col) {
    auto start = rowStart(row), end = rowEnd(start);
    if (end > start && (text[end - 1] == '\n' || end - start == size_t(textSize.columns()))) {
        --end;
    }
    cursor = std::min(start + col, end);
}
void Editor::key(uint32_t c) {
    // Normal typing and horizontal movement need no scan of a large document.
    Location loc;
    if (c == up || c == down || c == insertLine) {
        loc = location(cursor);
    }
    auto row = loc.row, col = cursor - loc.start;
    switch (c) {
    case up:
        if (multi && row) {
            position(row - 1, col);
        }
        break;
    case down:
        if (multi) {
            position(row + 1, col);
        }
        break;
    case left:
        if (cursor) {
            --cursor;
        }
        break;
    case right:
        if (cursor < text.size()) {
            ++cursor;
        }
        break;
    case 8:
        if (cursor < text.size()) {
            text.erase(cursor, 1);
        } else if (cursor) {
            text.erase(--cursor, 1);
        }
        break;
    case insertLine:
        if (multi && text.size() < 1048576) {
            cursor = loc.start;
            text.insert(cursor, 1, '\n');
        }
        break;
    case insertSpace:
        if (text.size() < 1048576) {
            text.insert(cursor, 1, ' ');
        }
        break;
    default:
        if (c == '\r') {
            c = '\n';
        }
        if ((c < 32 && !(multi && c == '\n')) || c > 0x10ffff) {
            break;
        }
        if (c == '\n' || cursor == text.size() || text[cursor] == '\n') {
            if (text.size() >= 1048576) {
                break;
            }
            text.insert(cursor, 1, c);
        } else {
            text[cursor] = c;
        }
        ++cursor;
    }
}
} // namespace term
