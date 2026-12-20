#pragma once
#include "adapter/Esp32Delay.h"
#include "adapter/Esp32Gpio.h"
#include "adapter/Esp32I2cBus.h"
#include "adapter/Esp32Millis.h"
#include "adapter/Esp32SpiPort.h"
#include "adapter/Esp32UartPort.h"
#include "adapter/SerialLog.h"
#include "rom_font.hpp"
#include "terminal.hpp"
#include <SD.h>
#include <board/Cst66xx.h>
#include <board/EinkDisplay.h>
#include <board/GDEQ031T10Profile.h>
#include <board/ModemTransport.h>
#include <board/PowerUp.h>
#include <board/Tca8418.h>
#include <drivers/A7682EDriver.h>
struct Hardware {
    Esp32I2cBus bus;
    Esp32Gpio gpio;
    Esp32Delay delay;
    Esp32Millis clock;
    SerialLog log;
    board::Xl9555 io { bus };
    Esp32SpiPort spi;
    board::EpdWire wire { spi, gpio, delay };
    board::EinkDisplay display { wire, &board::gdeq031t10Profile(), log };
    board::Tca8418 keys { bus, delay };
    board::Cst66xxTouch touch { bus, delay };
    board::TouchDecoder decoder;
    Esp32UartPort uart { Serial1, 115200, board::pin::kModemUartRx,
                         board::pin::kModemUartTx, 4096 };
    board::ModemTransport transport { uart, io, gpio, delay, clock, log };
    A7682EDriver modem { transport };
    File font;
    struct Cached {
        uint32_t code = 0;
        Glyph bits { };
    };
    std::array<Cached, 256> cache { };
    unsigned next = 0;
    bool begin(bool mountCard = true) {
        Wire.begin(13, 14, 100000);
        board::powerUp(io, gpio, delay);
        for (int p : { 3, 34, 48 }) {
            pinMode(p, OUTPUT);
            digitalWrite(p, HIGH);
        }
        bool mounted = mountCard && SD.begin(48, boardSpi(), 4000000);
        if (mounted) {
            font = SD.open("/ba67-font.bin");
        }
        pinMode(board::pin::kKeyboardBacklight, OUTPUT);
        digitalWrite(board::pin::kKeyboardBacklight, LOW);
        keys.begin();
        touch.begin();
        uart.begin();
        transport.begin();
        display.begin();
        return mounted;
    }
    const Glyph& glyph(uint32_t c) {
        if (c < 256) {
            return rom[c];
        }
        for (auto& e : cache) {
            if (e.code == c) {
                return e.bits;
            }
        }
        auto& e = cache[next++ % cache.size()];
        e.code  = c;
        e.bits  = rom['?'];
        if (font && c < font.size() / sizeof(Glyph) && font.seek(c * sizeof(Glyph))) {
            Glyph bitmap;
            if (font.read(bitmap.data(), bitmap.size()) == bitmap.size()) {
                e.bits = bitmap;
            }
        }
        return e.bits;
    }
    void cell(int x, int y, uint32_t c, int scale = 1) {
        bool inv   = c >> 31;
        auto& bits = glyph(c & 0x7fffffff);
        for (int row = 0; row < 8; ++row) {
            for (int col = 0; col < 8; ++col) {
                if (bool(bits[row] & (128 >> col)) != inv) {
                    const int py = term::margin + y * term::cellHeight + row * 2 * scale;
                    const int px = x * 8 + col * scale;
                    for (int dy = 0; dy < 2 * scale; ++dy) {
                        for (int dx = 0; dx < scale; ++dx) {
                            display.setPixel(px + dx, py + dy, true);
                        }
                    }
                }
            }
        }
    }
    void bodyCell(int x, int y, uint32_t c, term::ViewTextSize size) {
        const int stride = size.scale();
        cell(x * stride, 2 + y * stride, c, stride);
    }
};
