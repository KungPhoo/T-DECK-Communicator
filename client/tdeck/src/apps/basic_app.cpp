#include "apps.hpp"
#include "app_runtime.hpp"
#include "../basic_impl.h"
#include "../board.hpp"
#include <cctype>
#include <cstring>

namespace {
BASIC_TDECK console;
uint32_t lastFrame         = 0;
bool firstKey              = true;
constexpr size_t fileLimit = 1024 * 1024;

std::string basicFilePath(const std::string& name) {
    if (!client::sdOK || name.empty()) {
        return { };
    }
    size_t start = name.front() == '/' ? 1 : 0;
    for (;;) {
        auto end  = name.find('/', start);
        auto part = name.substr(start, end - start);
        std::transform(part.begin(), part.end(), part.begin(), [](unsigned char c) { return std::tolower(c); });
        if (!disk::basenameOK(part) || part.back() == '.') {
            return { };
        }
        if (end == name.npos) {
            break;
        }
        start = end + 1;
    }
    return name.front() == '/' ? name : "/documents/" + name;
}
}

std::string BASIC_TDECK::readFile(std::string& filename) {
    const auto path = basicFilePath(filename);
    std::string data;
    STATUS = !path.empty() && disk::read(path, data, fileLimit) ? 0 : 1;
    if (STATUS) {
        client::say("BASIC file read failed");
    }
    return data;
}

void BASIC_TDECK::writeFile(std::string& filename, const char* text) {
    const auto path = basicFilePath(filename);
    STATUS          = !path.empty() && std::strlen(text) <= fileLimit && disk::save(path, text) ? 0 : 1;
    if (STATUS) {
        client::say("BASIC file write failed");
    }
}

namespace client {
void openBasic(const std::string& path) {
    pushView(View::Basic);
    console.clearScreen();
    BASIC::basicReset(&console);
    if (!path.empty()) {
        BASIC::basicSendInput("LOAD \"" + path + "\"");
    }
}

void closeBasic() {
    BASIC::basicReset(nullptr);
    editor = Editor { };
}

static void basicPrompt() {
    auto message = notice;

    startEdit(basicEditId, BASIC::basicDirectMode() ?  "READY." : "INPUT?", "", false);
    notice   = std::move(message);
    firstKey = true;
}

void serviceBasic(uint32_t now) {
    if (view != View::Basic || editing || kbdLocked || callVisible() || dialogShowing()) {
        return;
    }
    const uint32_t started = micros();
    auto result = BASIC::basicStep();
    for (unsigned steps = 1; result == BASIC::RUNNING && steps < 10 && micros() - started < 2000; ++steps) {
        result = BASIC::basicStep();
    }
    if (result == BASIC::QUIT) {
        backView();
        return;
    }
    if (result == BASIC::ERROR) {
        say(BASIC::basicError());
    }
    if (result == BASIC::NEED_INPUT || result == BASIC::ERROR) {
        basicPrompt();
    }
    if (console.changed && now - lastFrame >= 350) {
        dirty = true;
    }
}

void stopBasic() {
    BASIC::basicStop();
    basicPrompt();
    say("BREAK");
}

void submitBasic() {
    BASIC::basicSendInput(encode(editor.text), true);
    notice.clear();
    editing = false;
    editor  = Editor { };
    keyboard.untoggleAllKeys();
    keyboard.altlock = false;
    dirty = true;
}

void basicEditorKey(uint32_t c) {
    if (c == 27) {
        if (BASIC::basicDirectMode()) {
            backView();
        } else {
            stopBasic();
        }
    } else if (c == '\r' || c == ok) {
        submitBasic();
    } else if (c == ' ' && BASIC_TDECK::recallLine(editor)) {
        firstKey = false;
    } else if (firstKey && c == ' ' && editor.text.empty() && BASIC::basicDirectMode()) {
        firstKey = false;
        int n    = BASIC::basicLastLine() + 10;
        if (n > 63999) {
            say("Maximum line number is 63999");
            return;
        }
        for (char digit : std::to_string(n) + " ") {
            editor.key(digit);
        }
    } else {
        editor.key(c);
        if (!editor.text.empty()) {
            firstKey = false;
        }
    }
}

void drawBasic() {
    for (int y = 0; y < console.rows; ++y) {
        for (int x = 0; x < term::width; ++x) {
            if (auto c = console.cell(x, y)) {
                hw.cell(x, y + console.firstRow, c);
            }
        }
    }
    if (editing) {
        line(console.editorRow, editTitle);
        drawEditorRows(console.editorRow + 1, 3);
    } else {
        line(console.editorRow, "Q stop");
    }
    console.changed = false;
    lastFrame       = millis();
}
}
