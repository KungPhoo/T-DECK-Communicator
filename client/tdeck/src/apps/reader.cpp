#include "apps.hpp"
#include "app_runtime.hpp"
#include "../reader.hpp"
#include "../board.hpp"

namespace client {

static Reader reader;
static bool returnHome = false;

void openReader(const std::string& path, bool fromHome) {
    if (!reader.open(path, !fromHome)) {
        say(fromHome ? "Cannot read /help.txt on SD" : "Cannot read UTF-8 text or save position");
        return;
    }
    returnHome = fromHome;
    beginView(View::Reader);
}

void readerKey(uint32_t c) {
    if (c == '\b' || c == 27) {
        if (returnHome) {
            device();
            return;
        }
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
    const std::string back = returnHome ? "⇦ Home" : "⇦ Files";
    return back + (reader.next || !reader.history.empty() ? " | SPC ⏷ 🗚SPC ⏶ | Q 🏠" : " | Q 🏠");
}

} // namespace client
