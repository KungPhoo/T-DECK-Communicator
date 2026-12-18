#include "apps.hpp"
#include "app_runtime.hpp"

namespace client {

void device() {
    beginView(View::Device);
    add('g', { "Communicator" });
    act("web", " 🔄 Open server");
    br();
    act("settings", " 🔧 Device settings");
    br();
    act("files", " 📁 Documents");
    br();
    act("sms", " 🗩 SMS, 📞 Calls");
    br();
    act("contacts", " Contacts");
    br();
    act("modes", " 📳 Modes");
    br();
    act("usb", " 🖬 USB drive");
    br();
    act("info", " 📊 Info");
    br();
    act("basic", " 🖳 BASIC");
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
