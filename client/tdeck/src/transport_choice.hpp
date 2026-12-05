#pragma once
enum class Transport { Offline,
                       Wifi,
                       Cellular };
constexpr Transport selectTransport(bool wifiConnected, bool cellularRegistered,
                                    bool wifiCooling) {
    if (wifiConnected && (!wifiCooling || !cellularRegistered)) {
        return Transport::Wifi;
    }
    if (cellularRegistered) {
        return Transport::Cellular;
    }
    return Transport::Offline;
}
