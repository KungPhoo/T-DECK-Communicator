#include "apps.hpp"
#include "app_runtime.hpp"

namespace client {

void device() {
    beginView(View::Device);
    add('g', { "Communicator" });
    act("web", " 🔄 Web Rooms");
    br();
    act("modes", " 📳 Modes");
    br();
    act("files", " 📁 Files");
    br();
    act("contacts", " 👤 Contacts");
    br();
    act("basic", " 🖳 BASIC");
    br();
    act("sms", " 🗩 SMS, 📞 Calls");
    br();
    act("usb", " 🖬 USB drive");
    br();
    act("settings", " 🔧 Device Settings");
    br();
    act("info", " 📊 Info");
    br();
    act("help", " ? Help");
    br();
    page.layout();
}

void openDeviceApp(const std::string& target) {
    if (target == "basic") {
        openBasic();
    } else if (target == "usb") {
        openUsbDrive();
    } else if (target == "info") {
        beginView(View::Info);
        refreshInfo();
    } else if (target == "help") {
        openReader("/help.txt", true);
    } else if (target == "modes") {
        modesPage();
    } else if (target == "settings") {
        settingsPath = "/device.ini";
        settingsPage();
    } else if (target == "web") {
        webHome();
    } else if (target == "files") {
        openDocuments();
    } else if (target == "contacts") {
        openContacts();
    } else if (target == "sms") {
        callMinimized = false;
        smsPage();
    }
}

} // namespace client
