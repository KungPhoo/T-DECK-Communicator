#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace term {
using Text          = std::u32string;
using Fields        = std::map<std::string, std::string>;
constexpr int width = 30, height = 16, maxRows = 768;
constexpr char32_t inverse = 0x80000000u;
constexpr int margin = 8, cellHeight = 16, footer = height + 2;

struct ViewTextSize {
    bool large = false;
    constexpr int scale() const { return large ? 2 : 1; }
    constexpr int columns() const { return width / scale(); }
    constexpr int rows() const { return height / scale(); }
};

constexpr char shortcuts[] = "PAWERTISXCVBNMFGHJKLUDOYZ";
constexpr char inverseVideo[] = "\x16";

std::string inv(const char* str);
std::string inv(char c);
bool decode(const std::string&, Text&);
std::string encode(const Text&);
std::string form(const Fields&);
struct Record {
    char op;
    std::vector<std::string> args;
};
struct Control {
    size_t record;
    int row, x, keyX, length;
    char initial = 0;
};
struct Page {
    ViewTextSize textSize;
    std::vector<Record> records;
    std::vector<char32_t> cells;
    std::vector<Control> controls;
    Fields values;
    int offset   = 0;
    bool clipped = false;
    bool parse(const std::string& stream);
    void layout();
    void scroll(int direction);
    int hit(int x, int y) const;
    int shortcut(char key) const;
    char32_t cell(int x, int y) const;
    int lastOffset() const;

private:
    void updateShortcuts() const;
    mutable int shortcutOffset = -1;
    mutable size_t firstShortcut = 0, visibleShortcuts = 0;
    mutable std::array<char, sizeof(shortcuts) - 1> visibleKeys { };
};
constexpr uint32_t up = 0x110000, down = up + 1, left = up + 2, right = up + 3,
                   ok = up + 4, lock = up + 5, previous = up + 6,
                   insertSpace = up + 7, insertLine = up + 8, picker = up + 9,
                   mute = up + 10;
struct Keyboard {
    enum class InputMode { Normal, Basic, BasicNumber };
    bool shift = false, alt = false, altlock = false, sym = false, mic = false, german = false;
    uint32_t press(unsigned scan, InputMode mode = InputMode::Normal);
    void untoggleAllKeys();
};
struct Editor {
    ViewTextSize textSize;
    Text text;
    size_t cursor = 0;
    bool multi    = false;
    struct Location {
        size_t row = 0, start = 0;
    };
    Location location(size_t index) const;
    size_t rowStart(size_t row) const;
    size_t rowEnd(size_t start) const;
    void key(uint32_t);
    void position(size_t row, size_t column);
};
} // namespace term
