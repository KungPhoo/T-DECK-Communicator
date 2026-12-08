#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"
#include <Preferences.h>

namespace client {

void modesPage() {
    beginView(View::Modes);
    add('g', { "Modes" });
    const char* names[] = { "Normal", "Bedtime", "Do not disturb" };
    for (int i = 0; i < 3; ++i) {
        act("mode" + std::to_string(i),
            std::string(int(mode) == i ? " ▶" : "  ") + names[i]);
            br();
    }
    act("poweroff", "  Power off");
    page.layout();
}

static void powerOff() {
    if (networkBusy() || haveSms || hw.modem.hasPendingSms() || incomingCall || activeCall || hw.modem.state() == ModemState::Dialing) {
        say("Device busy. Try again.");
        return;
    }
    uint8_t address = 0, id, input = 0, control;
    for (auto chip : { board::i2c::kChargerSy6970, board::i2c::kChargerBq25896 }) {
        if (hw.bus.readRegister(chip, 0x14, id) && ((id >> 3) & 7) == (chip == board::i2c::kChargerSy6970 ? 1 : 0)) {
            address = chip;
            break;
        }
    }
    if (!address || !hw.bus.readRegister(address, 0x11, input) || !hw.bus.readRegister(address, 0x09, control)) {
        say("Charger unavailable");
        return;
    }
    if (input & 0x80) {
        say("Power off was blockes. Try again.");
        return;
    }
    say("Powering off...");
    draw();
    stopMusic();
    resumePlaylist = notificationPending = false;
    hw.modem.shutdown();
    auto start = millis();
    while (hw.modem.state() != ModemState::Off && millis() - start < 15000) {
        hw.modem.poll();
        delay(10);
    }
    if (hw.modem.state() == ModemState::Off && hw.bus.readRegister(address, 0x11, input) && !(input & 0x80)) {
        // Both MAX charger variants use REG09[5] for BATFET disable; clear the delay bit.
        if (hw.bus.writeRegister(address, 0x09, (control & ~0x08) | 0x20)) {
            delay(1000);
        }
    }
    applySettings();
    say("Power off failed; check USB");
}

void modeAction(const std::string& target) {
    if (target == "poweroff") {
        dialog("Power off the device?", powerOff);
        return;
    }
    if (target.size() == 5 && target.compare(0, 4, "mode") == 0) {
        if (networkBusy()) {
            say("Request active. Try again.");
            return;
        }
        mode = static_cast<Mode>(target[4] - '0');
        prefs.putUChar("mode", static_cast<uint8_t>(mode));
        applySettings();
        modesPage();
        return;
    }
}

} // namespace client
