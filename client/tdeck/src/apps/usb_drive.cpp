#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"
#include "../usb_drive.hpp"

namespace client {

void openUsbDrive() {
    dialog("Share the entire SD card with the computer? Calls and apps pause.", [](){
        if (!sdOK || networkBusy() || hw.modem.hasPendingSms() || incomingCall || activeCall || hw.modem.state() == ModemState::Dialing) {
            say(sdOK ? "Device busy. Try again." : "No SD card mounted");
            return;
        }
        stopMusic();
        hw.font.close();
        SD.end();
        usbDrive::nextBoot = usbDrive::bootTag;
        ESP.restart();
    });
}

bool beginUsbMode() {
    usbDrive::running  = esp_reset_reason() == ESP_RST_SW && usbDrive::nextBoot == usbDrive::bootTag;
    usbDrive::nextBoot = 0;
    if (usbDrive::running) {
        hw.begin(false);
        hw.display.beginFrame();
        line(0, "USB drive", true);
        line(3, "Connect USB to your computer.");
        line(5, "Eject the card on the computer");
        line(6, "before unplugging or resetting.");
        // The panel retains the previous screen across the reboot.
        hw.display.requestFullRefresh();
        hw.display.endFrame();
        if (!usbDrive::begin()) {
            hw.display.beginFrame();
            line(0, "USB drive", true);
            line(3, "USB or SD setup failed.");
            line(5, "Press Enter to return.");
            hw.display.requestFullRefresh();
            hw.display.endFrame();
            usbDrive::ejected.store(true);
        }
        return true;
    }
    return false;
}

bool serviceUsbMode() {
    if (usbDrive::running) {
        static bool showedExit      = false;
        static bool readyOnLastLoop = false;
        bool ready                  = usbDrive::ejected.load();
        if (ready && !showedExit) {
            if (usbDrive::sectors && usbDrive::deviceReady) {
                hw.display.beginFrame();
                line(0, "USB drive", true);
                line(3, "SD card ejected.");
                line(5, "Press Enter to return.");
                hw.display.requestFullRefresh();
                hw.display.endFrame();
            }
            showedExit = true;
        }
        board::KeyEvent event;
        while (hw.keys.next(event)) {
            if (ready && readyOnLastLoop && event.pressed && keyboard.press(event.code) == '\r') {
                ESP.restart();
            }
        }
        readyOnLastLoop = ready;
        delay(20);
        return true;
    }
    return false;
}

} // namespace client
