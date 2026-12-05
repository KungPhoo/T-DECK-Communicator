#pragma once
#include <cstdlib>
#include <string>
inline std::string endpointURL(std::string s) {
    if (s.compare(0, 8, "https://") || s.find_first_of("@?#\\ \r\n\t") != s.npos) {
        return { };
    }
    auto slash       = s.find('/', 8);
    std::string host = s.substr(8, slash == s.npos ? s.npos : slash - 8);
    auto colon       = host.find(':');
    if (colon != host.npos) {
        auto port = host.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != port.npos) {
            return { };
        }
        auto number = std::strtoul(port.c_str(), nullptr, 10);
        if (!number || number > 65535) {
            return { };
        }
        host.resize(colon);
    }
    if (host.empty() || host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") != host.npos) {
        return { };
    }
    if (s.size() >= 10 && s.compare(s.size() - 10, 10, "/index.php") == 0) {
        return s;
    }
    if (s.back() != '/') {
        s += '/';
    }
    return s + "index.php";
}
