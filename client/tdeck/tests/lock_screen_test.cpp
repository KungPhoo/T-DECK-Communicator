#include "../src/lock_screen.hpp"
#include <cassert>

static term::Text render(const std::string& bytes) {
    size_t i = 0;
    return readLockScreen([&]() { return i < bytes.size() ? int(uint8_t(bytes[i++])) : -1; });
}

int main() {
    static_assert(lockUnreadGlyph(0) == U' ' && lockUnreadGlyph(1) == U'🔔' && lockUnreadGlyph(2) == U'🔔');
    static_assert(lockArt(-1, false) == LockArt::Normal);
    static_assert(lockArt(30, true) == LockArt::Bell);
    static_assert(lockArt(29, false) == LockArt::Battery && lockArt(29, true) == LockArt::Battery);
    assert(render("").empty());
    assert(render("\xF0\x9F").empty());
    assert(render(u8"\uFEFFHé🔒") == U" Hé🔒");
    const auto row = std::string(term::width - 1, 'X');
    for (const auto& separator : { "", "\r", "\n", "\r\n" }) {
        assert(render(row + separator + "Y") == U" " + term::Text(term::width - 1, U'X') + U"Y");
    }
    assert(render("\n\nX") == term::Text(2 * term::width, U' ') + U"X");
    const size_t capacity = term::width * term::footer;
    assert(render(std::string(capacity, 'x') + "\xff") == U" " + term::Text(capacity - 1, U'x'));
}
