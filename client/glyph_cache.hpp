#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// One byte per row of an 8 x 8 monochrome glyph, most significant bit at left.
// The display driver owns the fixed font. Load rasterizes one Unicode code point.
namespace communicator {
using Glyph = std::array<std::uint8_t, 8>;

class GlyphCache {
public:
    explicit GlyphCache(const std::array<Glyph, 128>& ascii) : ascii_(ascii) {}

    template<class Load>
    const Glyph& lookup(char32_t character, Load load) {
        if (character < 128) return ascii_[character];
        for (std::size_t i = 0; i < used_; ++i)
            if (entries_[i].character == character) return entries_[i].bitmap;
        Glyph bitmap{};
        if (!load(character, bitmap)) return ascii_['?'];
        auto& entry = entries_[next_];
        entry = {character, bitmap};
        next_ = (next_ + 1) % entries_.size();
        if (used_ < entries_.size()) ++used_;
        return entry.bitmap;
    }
private:
    struct Entry { char32_t character; Glyph bitmap; };
    const std::array<Glyph, 128>& ascii_;
    std::array<Entry, 128> entries_{};
    std::size_t used_ = 0;
    std::size_t next_ = 0;
};
}
