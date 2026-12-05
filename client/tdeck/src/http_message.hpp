#pragma once
#include "terminal.hpp"
#include <ArduinoJson.h>
#include <cctype>

// Extract display text only. Never pass server markup or actions into the UI.
inline std::string httpMessage(const std::string& body, std::string type) {
    term::Page native;
    std::string message;
    if (body.find('\x1d') != body.npos && native.parse(body)) {
        for (const auto& rec : native.records) {
            if (rec.op == 'T') {
                message += rec.args[0] + " ";
            }
        }
    } else {
        for (char& c : type) {
            c = std::tolower((unsigned char)c);
        }
        auto first = body.find_first_not_of(" \r\n\t");
        if (first == body.npos) {
            return { };
        }
        if (type.find("json") != type.npos || body[first] == '{') {
            JsonDocument json;
            if (body.size() <= 16384 && !deserializeJson(json, body)) {
                for (auto line : json["lines"].as<JsonArray>()) {
                    if (line.is<const char*>()) {
                        message += line.as<std::string>() + " ";
                    }
                }
                for (auto key : { "message", "detail", "error", "title" }) {
                    if (message.empty() && json[key].is<const char*>()) {
                        message = json[key].as<std::string>();
                    }
                }
            }
        } else if (type.find("html") != type.npos || body[first] == '<') {
            // Prefer a human-readable explanation over a generic page title.
            auto html  = body.substr(0, 16384);
            auto lower = html;
            for (char& c : lower) {
                c = std::tolower((unsigned char)c);
            }
            for (std::string tag : { "p", "h1", "title" }) {
                size_t start = 0;
                while ((start = lower.find("<" + tag, start)) != lower.npos) {
                    start += tag.size() + 1;
                    if (start >= lower.size() || (lower[start] != '>' && !std::isspace((unsigned char)lower[start]))) {
                        continue;
                    }
                    auto open = lower.find('>', start), close = lower.find("</" + tag + ">", start);
                    if (open == lower.npos || close == lower.npos || close <= open) {
                        break;
                    }
                    bool markup = false;
                    for (size_t i = open + 1; i < close; ++i) {
                        if (html[i] == '<') {
                            markup = true;
                        } else if (html[i] == '>') {
                            markup = false;
                        } else if (!markup) {
                            message += html[i];
                        }
                    }
                    if (message.find_first_not_of(" \r\n\t") != message.npos) {
                        break;
                    }
                    message.clear();
                    start = close + tag.size() + 3;
                }
                if (!message.empty()) {
                    break;
                }
            }
        } else if (type.empty() || type.find("text/") == 0) {
            message = body.substr(0, 2048);
        }
    }
    std::string clean;
    for (unsigned char c : message) {
        if (c <= 32 || c == 127) {
            if (!clean.empty() && clean.back() != ' ') {
                clean += ' ';
            }
        } else {
            clean += c;
        }
    }
    if (!clean.empty() && clean.back() == ' ') {
        clean.pop_back();
    }
    if (clean.size() > 1024) {
        size_t end = 1021;
        while ((static_cast<unsigned char>(clean[end]) & 0xc0) == 0x80) {
            --end;
        }
        clean.resize(end);
        clean += "...";
    }
    term::Text decoded;
    if (!term::decode(clean, decoded)) {
        for (char& c : clean) {
            if (static_cast<unsigned char>(c) >= 128) {
                c = '?';
            }
        }
    }
    return clean;
}
