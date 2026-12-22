#include "apps.hpp"
#include "app_runtime.hpp"

namespace client {

void device() {
    resetScreens();
    beginView(View::Device);
    add('g', { "Communicator" });
    act("web", " 🔄 Web Rooms");
    br();
    act("modes", " 📳 Modes");
    br();
    act("alarms", " ⏰ Alarms");
    br();
    act("timers", " ⏱ Timers");
    br();
    act("contacts", " 👤 Contacts");
    br();
    act("sms", " 🗩 SMS");
    br();
    act("call", " 📞 Phone");
    br();
    act("files", " 📁 Files");
    br();
    act("basic", " 🖳 BASIC");
    br();
    act("usb", " 🖬 USB drive");
    br();
    act("settings", " 🔧 Options");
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
        pushView(View::Info);
        refreshInfo();
    } else if (target == "help") {
        openReader("/help.txt", true);
    } else if (target == "modes") {
        pushView(View::Modes);
        modesPage();
    } else if (target == "alarms") {
        pushView(View::Alarms);
        alarmsPage();
    } else if (target == "timers") {
        openTimers();
    } else if (target == "settings") {
        settingsPath = "/device.ini";
        pushView(View::Settings);
        settingsPage();
    } else if (target == "web") {
        webHome();
    } else if (target == "files") {
        openDocuments();
    } else if (target == "contacts") {
        openContacts();
    } else if (target == "sms") {
        smsPage();
    } else if (target == "call") {
        callMinimized = false;
        callPage();
    }
}

} // namespace client
