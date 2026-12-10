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

void makeAbsolutePath(std::string path){
    if(path.length()>0 && path[0] == '/'){return;}
    path = "/documents/"+path;
}

bool validFile(const std::string& name) {
    if (!client::sdOK || !disk::basenameOK(name) || name.back() == '.') {
        return false;
    }
    std::string folded(name);
    std::transform(folded.begin(), folded.end(), folded.begin(), [](unsigned char c) { return std::tolower(c); });
    return disk::basenameOK(folded);
}
}

std::string BASIC_TDECK::readFile(std::string& filename) {
    makeAbsolutePath(filename);
    std::string data;
    STATUS = validFile(filename) && disk::read(filename, data, fileLimit) ? 0 : 1;
    if (STATUS) {
        client::say("BASIC file read failed");
    }
    return data;
}

void BASIC_TDECK::writeFile(std::string& filename, const char* text) {
    makeAbsolutePath(filename);
    STATUS = validFile(filename) && std::strlen(text) <= fileLimit && disk::save( filename, text) ? 0 : 1;
    if (STATUS) {
        client::say("BASIC file write failed");
    }
}

namespace client {
void openBasic() {
    beginView(View::Basic);
    console = BASIC_TDECK { };
    BASIC::basicReset(&console);
}

void closeBasic() {
    BASIC::basicReset(nullptr);
    editor = Editor { };
}

static void basicPrompt() {
    auto message = notice;
    startEdit(basicEditId, "READY.", "", false);
    notice   = std::move(message);
    firstKey = true;
}

void serviceBasic(uint32_t now) {
    if (view != View::Basic || editing || kbdLocked || callVisible() || !modal.empty()) {
        return;
    }
    auto result = BASIC::basicStep();
    if (result == BASIC::QUIT) {
        device();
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
    auto input = encode(editor.text);
    console.print(input.c_str());
    console.print("\n");
    BASIC::basicSendInput(input);
    notice.clear();
    editing = false;
    editor  = Editor { };
    keyboard.untoggleAllKeys();
    dirty = true;
}

void basicEditorKey(uint32_t c) {
    if (c == 27) {
        if (BASIC::basicDirectMode()) {
            device();
        } else {
            stopBasic();
        }
    } else if (c == '\r' || c == ok) {
        submitBasic();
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
        for (int x = 0; x < width; ++x) {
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
