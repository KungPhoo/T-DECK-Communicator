#include "apps.hpp"
#include "app_runtime.hpp"
#include "../reader.hpp"
#include "../board.hpp"

namespace client {

static Reader reader;

void openReader(const std::string& path) {
    if (!reader.open(path)) {
        say("Cannot read UTF-8 text or save position");
        return;
    }
    beginView(View::Reader);
}

void readerKey(uint32_t c) {
    if (c == '\b' || c == 27) {
        filesPage();
        selectFile(reader.path);
        return;
    }
    if (c == ' ' || c == previous) {
        if (!reader.turn(c == previous)) {
            say("Read failed");
        }
    }
}

void drawReader() {
    for (size_t i = 0; i < reader.visible.size() && i < width * height; ++i) {
        hw.cell(i % width, i / width + 2, reader.visible[i]);
    }
}

std::string readerFooter() {
    return reader.next || !reader.history.empty() ? "Del Files | SPC ⏷ ⍙SPC ⏶ | Q 🏠" : "Del Files | Q 🏠";
}

} // namespace client
