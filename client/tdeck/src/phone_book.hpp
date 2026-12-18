#pragma once
#include <string>

namespace client {
inline std::string phoneKey(const std::string& number) {
    std::string key;
    for (char c : number) {
        if ((c >= '0' && c <= '9') || (c == '+' && key.empty())) {
            key += c;
        } else if (c != ' ' && c != '(' && c != ')' && c != '-' && c != '.') {
            return {};
        }
    }
    if (key.rfind("00", 0) == 0) {
        key.replace(0, 2, "+");
    }
    return key == "+" ? std::string{} : key;
}

// find name from number
// book is "\nnumber\tname\n..."
inline std::string lookupPhone(const std::string& book, const std::string& number) {
    const auto key = phoneKey(number);
    if (!key.empty()) {
        auto pos = book.find("\n" + key + "\t");
        if (pos != book.npos) {
            pos += key.size() + 2;
            return book.substr(pos, book.find('\n', pos) - pos);
        }
    }
    return number.empty() ? "Unknown caller" : number;
}
}
