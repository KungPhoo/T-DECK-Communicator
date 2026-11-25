#include "../client/glyph_cache.hpp"
#include <cassert>
int main() {
    using namespace communicator;
    std::array<Glyph, 128> ascii{};
    ascii['?'][0] = 99;
    GlyphCache cache(ascii);
    int calls = 0;
    auto load = [&](char32_t c, Glyph& out) {
        ++calls;
        out[0] = static_cast<unsigned char>(c);
        return c != 0xfffd;
    };
    assert(&cache.lookup(U'A', load) == &ascii['A']);
    cache.lookup(128, load);
    cache.lookup(128, load);
    assert(calls == 1);
    for (char32_t c = 129; c <= 256; ++c) cache.lookup(c, load);
    cache.lookup(128, load);
    assert(calls == 130);
    assert(cache.lookup(0xfffd, load)[0] == 99);
}
