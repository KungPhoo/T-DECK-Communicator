#include "apps.hpp"
#include "app_runtime.hpp"

namespace client {

void device() {
    beginView(View::Device);
    add('g', { "Communicator" });
    act("web", "Open server");
    act("settings", "Device settings");
    act("files", "Documents");
    act("sms", "SMS and calls");
    act("modes", "Modes");
    act("usb", "USB drive");
    act("info", "Info");
    page.layout();
}

void openDeviceApp(const std::string& target) {
    if (target == "usb") {
        openUsbDrive();
    } else if (target == "info") {
        beginView(View::Info);
        refreshInfo();
    } else if (target == "modes") {
        modesPage();
    } else if (target == "settings") {
        settingsPath = "/device.ini";
        settingsPage();
    } else if (target == "web") {
        webHome();
    } else if (target == "files") {
        openDocuments();
    } else if (target == "sms") {
        callMinimized = false;
        smsPage();
    }
}

} // namespace client
