#include "apps.hpp"
#include "app_runtime.hpp"

namespace client {

static std::string folder = "/", filename;
static std::string lastOpened;
static std::vector<std::string> files;
static size_t selected = 0;

static std::string childPath(const std::string& name) {
    return folder == "/" ? folder + name : folder + "/" + name;
}
constexpr size_t fileRows = height - 2;
static size_t fileTop() { return selected / fileRows * fileRows; }
void filesPage() {
    beginView(View::Files);
    files.clear();
    File dir = SD.open(folder.c_str());
    if (!dir || !dir.isDirectory()) {
        say("Cannot open folder on SD");
        return;
    }
    for (File f = dir.openNextFile(); f && files.size() < 512;
         f      = dir.openNextFile()) {
        std::string n = f.name();
        if (n != "." && n != ".." && disk::basenameOK(n, /*allowSpaces=*/true)) {
            files.push_back(n + (f.isDirectory() ? "/" : ""));
        }
    }
    std::sort(files.begin(), files.end());
    if (folder != "/") {
        files.insert(files.begin(), "..");
    }
    if (selected >= files.size()) {
        selected = 0;
    }
}
static std::string extension(const std::string& s) {
    auto p = s.rfind('.');
    if (p == s.npos) {
        return { };
    }
    auto e = s.substr(p);
    for (auto& c : e) {
        c = tolower(c);
    }
    return e;
}
static bool audioFile(const std::string& name) {
    auto e = extension(name);
    return e == ".mp3" || e == ".wav";
}

static void parentFolder() {
    auto split = folder.rfind('/');
    auto child = folder.substr(split + 1) + "/";
    folder.resize(std::max<size_t>(1, split));
    selected = 0;
    filesPage();
    auto entry = std::find(files.begin(), files.end(), child);
    if (entry != files.end()) {
        selected = entry - files.begin();
    }
}
static void openFile(bool edit) {
    if (files.empty()) {
        return;
    }
    auto name = files[selected];
    if (name == "..") {
        if (!edit) {
            parentFolder();
        }
        return;
    }
    std::string path = childPath(name);
    if (name.back() == '/') {
        if (edit) {
            return;
        }
        folder   = path.substr(0, path.size() - 1);
        selected = 0;
        filesPage();
        return;
    }
    if (!edit && extension(name) == ".bas") {
        lastOpened = path;
        openBasic(path);
        return;
    }
    if (!edit && name.size() > 4 && name.substr(name.size() - 4) == ".ini") {
        std::string contents;
        if (!disk::read(path, contents, 16384)) {
            say("INI file too large or unreadable");
            return;
        }
        documentSettings = disk::parse(contents);
        documentTranslations.clear();
        if (disk::read(path + ".tra", contents, 16384)) {
            documentTranslations = disk::parse(contents);
        }
        lastOpened = path;
        settingsPath = path;
        settingsPage();
        return;
    }
    if (audioFile(name) && !edit) {
        playlist.clear();
        for (size_t i = selected; i < files.size(); ++i) {
            if (audioFile(files[i])) {
                playlist.push_back(childPath(files[i]));
            }
        }
        track = 0;
        play();
        return;
    }
    if (edit) {
        Editor next;
        bool trimmed = false;
        if (!disk::readText(path, next.text, trimmed)) {
            say("Cannot open UTF-8 editor");
            return;
        }
        next.multi = true;
        editor     = std::move(next);
        lastOpened = path;
        filename   = path;
        editId     = -2;
        editTitle  = name;
        editing    = true;
        showPasswords     = false;
        dirty      = true;
        if (trimmed) {
            say("Trimmed to 1M characters");
        }
        return;
    }
    openReader(path);
    if (view == View::Reader) {
        lastOpened = path;
    }
}

void openDocuments() {
    folder = "/documents";
    if (!lastOpened.empty()) {
        auto split = lastOpened.rfind('/');
        auto parent = split == 0 ? "/" : lastOpened.substr(0, split);
        File dir = SD.open(parent.c_str());
        if (dir && dir.isDirectory()) {
            folder = parent;
        }
    }
    selected = 0;
    filesPage();
    selectFile(lastOpened);
}

void selectFile(const std::string& path) {
    auto entry = std::find_if(files.begin(), files.end(), [&](const auto& name) {
        return childPath(name) == path;
    });
    if (entry != files.end()) {
        selected = entry - files.begin();
        lastOpened = path;
    }
}

void commitFileEdit() {
    if (editId == -2) {
        if (!disk::saveText(filename, editor.text)) {
            say("Save failed");
            return;
        }
        editor = Editor { };
        filesPage();
        return;
    }
    auto v = encode(editor.text);
    if (!disk::basenameOK(v) || disk::exists(childPath(v))) {
        say("Use a new ASCII filename");
        return;
    }
    if (!disk::save(childPath(v), "")) {
        say("Create failed");
        return;
    }
    filesPage();
    editor = Editor { };
    dirty  = true;
}

void filesKey(uint32_t c) {
    if (c == 27) {
        if (folder != "/") {
            parentFolder();
        } else {
            stopMusic();
            device();
        }
        return;
    }
    if (c == 'n' || c == 'N') {
        startEdit(-1, "New filename", "", false);
        return;
    }
    if (c == ' ' || c == previous || c == up || c == down) {
        if (!files.empty()) {
            selected = (selected + ((c == ' ' || c == down) ? 1 : files.size() - 1)) % files.size();
        }
        return;
    }
    if (c == 'e' || c == 'E') {
        openFile(true);
        return;
    }
    if (c == '\r') {
        openFile(false);
        return;
    }
    if( c == 8){
        // up dir
        selected = 0; // ../
        // openFile(false);
    }
    if ((c == 'x' || c=='X') && !files.empty()) {
        std::string n = files[selected];
        if (n == ".." || n.back() == '/') {
            say("Select a regular file");
            return;
        }
        dialog("Delete " + n + "?", [n]() {
            bool done = SD.remove((childPath(n)).c_str());
            filesPage();
            if (!done) {
                say("Delete failed");
            }
        });
        return;
    }
}

void drawFiles() {
    line(2, folder, true);
    //       XXXXXXXXXXXXXXXXXXXXXXXXXXXXXX
    line(3, "↲ open|⇦ up|N new|E edit|X del");
    for (size_t i = fileTop(); i < files.size() && i < fileTop() + fileRows;
         ++i) {
        line(4 + i - fileTop(), files[i], i == selected);
    }
    line(footer, files.size() > 1 ? scrollFooterText() + " | Q 🏠" : " Q 🏠", true);
}

} // namespace client
