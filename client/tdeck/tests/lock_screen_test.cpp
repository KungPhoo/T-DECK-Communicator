#include "../src/lock_screen.hpp"
#include <cassert>

static term::Text render(const std::string& bytes) {
    size_t i = 0;
    return readLockScreen([&]() { return i < bytes.size() ? int(uint8_t(bytes[i++])) : -1; });
}

int main() {
    assert(render("").empty());
    assert(render("\xF0\x9F").empty());
    assert(render(u8"\uFEFFHé🔒") == U"Hé🔒");
    const auto row = std::string(term::width, 'X');
    for (const auto& separator : { "", "\r", "\n", "\r\n" }) {
        assert(render(row + separator + "Y") == term::Text(term::width, U'X') + U"Y");
    }
    assert(render("\n\nX") == term::Text(2 * term::width, U' ') + U"X");
    const size_t capacity = term::width * term::footer;
    assert(render(std::string(capacity, 'x') + "\xff") == term::Text(capacity, U'x'));
}
