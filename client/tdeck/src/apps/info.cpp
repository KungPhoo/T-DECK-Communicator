#include "apps.hpp"
#include "app_runtime.hpp"
#include "../board.hpp"
#include <WiFi.h>
#include <ctime>

namespace client {

static std::vector<std::string> infoRows;

static std::string percent(int value) {
    return value < 0 ? "unavailable" : std::to_string(value) + "%";
}

static int freePercent(uint64_t available, uint64_t total) {
    return total && available <= total ? int((available * 100 + total / 2) / total) : -1;
}

static const char* modemStatus(ModemState state) {
    switch (state) {
    case ModemState::Off:          return "off";
    case ModemState::PoweringOn:   return "starting";
    case ModemState::Initializing: return "initializing";
    case ModemState::Registering:  return "registering";
    case ModemState::Ready:        return hw.modem.inRegisteredSleep() ? "registered, asleep" : "registered";
    case ModemState::Dialing:      return "dialing";
    case ModemState::RingingIn:    return "ringing";
    case ModemState::InCall:       return "in call";
    case ModemState::Error:        return "error";
    }
    return "unknown";
}

static std::string nextEventText() {
    if (nextEventAt < 0) {
        return "unknown";
    }
    if (nextEventAt == 0) {
        return "none";
    }
    const auto now = time(nullptr);
    if (now < 1672531200) {
        return "waiting for clock";
    }
    auto seconds = nextEventAt - now;
    if (seconds <= 0) {
        return "due";
    }
    if (seconds < 60) {
        return "<1 min";
    }
    auto minutes = seconds / 60;
    if (minutes < 60) {
        return std::to_string(minutes) + " min";
    }
    return std::to_string(minutes / 60) + "h " + std::to_string(minutes % 60) + "m";
}

void refreshInfo() {
    auto sdTotal = sdOK ? SD.totalBytes() : 0;
    auto sdUsed  = sdTotal ? SD.usedBytes() : 0;
    auto wifi    = wifiPercent();
    std::vector<std::string> rows {
        // hw.modem.netlightReport(),
        "Battery: " + percent(battery) + (charging ? " (charging)" : ""),
        "RAM: " + percent(freePercent(ESP.getFreeHeap(), ESP.getHeapSize())),
        "PSRAM: " + percent(freePercent(ESP.getFreePsram(), ESP.getPsramSize())),
        "SD: " + percent(freePercent(sdTotal - sdUsed, sdTotal)),
        "Next event: " + nextEventText(),
        "Unread count: " + std::to_string(unread),
        std::string("Mode: ") + (quiet() ? "Do not disturb" : radiosAllowed() ? "Normal"
                                                                              : "Bedtime"),
        "Poll: " + (mode != Mode::Normal ? std::string("paused") : pollInterval ? std::to_string(pollInterval / 1000) + " s"
                                                                                   : "on home entry"),
        std::string("Sound: ") + (enabled("mute") ? "muted" : "on"),
        "CPU: " + std::to_string(getCpuFrequencyMhz()) + " MHz",
        "WiFi: " + (wifi >= 0 ? percent(wifi) : std::string(WiFi.getMode() == WIFI_OFF ? "off" : "disconnected")) + "Cell: " + percent(hw.modem.signalPercent()),
        std::string("Modem: ") + modemStatus(hw.modem.state()),
        std::string("Bluetooth: ") + (btOn ? "on" : "off") + "  Motion: " + (enabled("gyroscope") ? "on" : "off"),
        std::string("GPS: ") + (radiosAllowed() && enabled("gps") ? "on" : "off") + "   LoRa: " + (radiosAllowed() && enabled("lora") ? "on" : "off"),
        std::string("Build: ") + __DATE__ " " __TIME__,
    };
    if (rows != infoRows || (page.textSize.large && page.records.empty())) {
        infoRows = std::move(rows);
        if (page.textSize.large) {
            page.records.clear();
            add('g', { "Info" });
            for (const auto& text : infoRows) {
                add('T', { text });
            }
            page.layout();
        }
        dirty    = true;
    }
}

void drawInfo() {
    line(2, "Info", true);
    for (size_t i = 0; i < infoRows.size() && 3 + i < footer; ++i) {
        line(3 + i, infoRows[i]);
    }
    line(footer, " Q 🏠", true);
}

} // namespace client
