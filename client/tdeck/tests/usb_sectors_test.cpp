#include "../src/usb_sectors.hpp"
#include <array>
#include <cassert>
#include <numeric>

int main() {
    std::array<uint8_t, 1536> card;
    std::iota(card.begin(), card.end(), 0);
    const auto original = card;
    auto read           = [&](uint32_t block, uint8_t* buf) {
        assert(block < 3);
        memcpy(buf, card.data() + block * 512, 512);
        return true;
    };
    auto write = [&](uint32_t block, uint8_t* buf) {
        assert(block < 3);
        memcpy(card.data() + block * 512, buf, 512);
        return true;
    };
    auto fail = [](uint32_t, uint8_t*) { return false; };
    std::array<uint8_t, 700> data { };
    assert(usbDrive::transfer(false, 3, 0, 500, data.data(), 700, read, write) == 700);
    assert(std::equal(data.begin(), data.end(), original.begin() + 500));
    data.fill(0x87);
    assert(usbDrive::transfer(true, 3, 0, 500, data.data(), 700, read, write) == 700);
    assert(std::equal(card.begin(), card.begin() + 500, original.begin()));
    assert(std::equal(data.begin(), data.end(), card.begin() + 500));
    assert(std::equal(card.begin() + 1200, card.end(), original.begin() + 1200));
    const auto previous = card;
    assert(usbDrive::transfer(true, 3, 2, 500, data.data(), 13, read, write) == -1);
    assert(usbDrive::transfer(true, 3, 0, 8, data.data(), 16, fail, write) == -1);
    assert(usbDrive::transfer(true, 3, 0, 0, data.data(), 512, read, fail) == -1);
    assert(usbDrive::transfer(false, 3, UINT32_MAX, 500, data.data(), 1, read, write) == -1);
    assert(card == previous);
}
