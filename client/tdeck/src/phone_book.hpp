#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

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
// Rows are number, name and an optional favorite marker separated by tabs.
inline std::string lookupPhone(const std::string& book, const std::string& number) {
    const auto key = phoneKey(number);
    if (!key.empty()) {
        auto pos = book.find("\n" + key + "\t");
        if (pos != book.npos) {
            pos += key.size() + 2;
            return book.substr(pos, book.find_first_of("\t\n", pos) - pos);
        }
    }
    return number.empty() ? "Unknown caller" : number;
}

struct PhoneContact {
    std::string_view number, name;
    bool favorite;
};

inline std::vector<PhoneContact> phoneBookEntries(std::string_view book) {
    std::vector<PhoneContact> contacts;
    // The first two lines identify the server endpoint and account.
    const auto endpointEnd = book.find('\n');
    const auto accountEnd = endpointEnd == book.npos ? book.npos : book.find('\n', endpointEnd + 1);
    if (accountEnd == book.npos) {
        return contacts;
    }
    book.remove_prefix(accountEnd + 1);
    while (!book.empty()) {
        const auto end = book.find('\n');
        const auto row = book.substr(0, end);
        const auto tab = row.find('\t');
        if (tab != row.npos && tab != 0) {
            const auto value = row.substr(tab + 1);
            const auto marker = value.find('\t');
            const auto name = value.substr(0, marker);
            if (!name.empty()) {
                contacts.push_back({ row.substr(0, tab), name,
                                     marker != value.npos && value.substr(marker + 1) == "1" });
            }
        }
        book.remove_prefix(end == book.npos ? book.size() : end + 1);
    }
    std::stable_sort(contacts.begin(), contacts.end(), [](const PhoneContact& a, const PhoneContact& b) {
        if (a.favorite != b.favorite) {
            return a.favorite;
        }
        return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(),
                                            [](unsigned char x, unsigned char y) {
                                                return std::tolower(x) < std::tolower(y);
                                            });
    });
    return contacts;
}
}
