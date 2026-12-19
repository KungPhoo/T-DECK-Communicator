#include "../src/basic_impl.h"
#include <cassert>
#include <map>

namespace {
std::map<std::string, std::string> files;
}
std::string BASIC_TDECK::readFile(std::string& path) { return files.at(path); }
void BASIC_TDECK::writeFile(std::string& path, const char* text) { files[path] = text; }

int main() {
    using namespace BASIC;
    BASIC_TDECK console;
    auto submit = [](const std::string& s) { basicSendInput(s); return basicStep(); };
    basicReset(&console);
    assert(basicStep() == NEED_INPUT && basicDirectMode());
    assert(submit("10 INPUT A,B$") == NEED_INPUT);
    assert(submit("20 PRINT B$;A") == NEED_INPUT && basicLastLine() == 20);
    term::Editor editor;
    editor.text = U"020";
    editor.cursor = 3;
    assert(BASIC_TDECK::recallLine(editor));
    assert(editor.text == U"020 PRINT B$;A" && editor.cursor == 4);
    assert(!BASIC_TDECK::recallLine(editor));
    editor.text = U"21";
    editor.cursor = 2;
    assert(!BASIC_TDECK::recallLine(editor) && editor.text == U"21");
    assert(!basicWantsNumber());
    assert(submit("RUN") == RUNNING);
    assert(basicStep() == NEED_INPUT && !basicDirectMode());
    assert(basicWantsNumber());
    assert(basicStep() == NEED_INPUT);
    assert(submit("invalid") == ERROR && basicError() == "?REDO FROM START");
    assert(basicWantsNumber());
    assert(submit("3E0") == NEED_INPUT);
    assert(!basicWantsNumber());
    assert(submit("hello") == RUNNING);
    assert(basicStep() == NEED_INPUT && basicDirectMode());
    assert(console.cell(5, 0) == 'h');
    assert(submit("30 GOTO 30") == NEED_INPUT);
    assert(submit("RUN 30") == RUNNING && basicStep() == RUNNING);
    basicStop();
    assert(basicStep() == NEED_INPUT && basicLastLine() == 30);
    assert(submit("30") == NEED_INPUT && basicLastLine() == 20);
    assert(submit("10 BAD") == NEED_INPUT);
    assert(submit("RUN") == RUNNING && basicStep() == ERROR);
    assert(basicDirectMode() && basicError().find("IN 10") != std::string::npos);
    assert(basicStep() == NEED_INPUT);
    assert(submit("SAVE \"TEST.BAS\"") == NEED_INPUT && files.at("TEST.BAS").find("10 BAD") == 0);
    assert(submit("NEW") == NEED_INPUT && basicLastLine() == 0);
    assert(submit("LOAD \"TEST.BAS\"") == NEED_INPUT && basicLastLine() == 20);
    assert(submit("QUIT") == QUIT);
    basicReset(&console);
    assert(basicStep() == NEED_INPUT && basicLastLine() == 0);
    assert(submit("PRINT \"hi!🙂\"") == NEED_INPUT);

    assert(submit(R"(PRINT "Hello!")") == NEED_INPUT);
    assert(submit("PRINT !Hello!") == ERROR);

    basicSendInput(R"(10 print "MiX!":rem abc)");
    assert(basicStep() == NEED_INPUT);
    assert(submit(R"(save "Mixed.bas")") == NEED_INPUT);
    assert(files.at("Mixed.bas") == "10 PRINT \"MiX!\":REM ABC\n");
    files["/tools/demo.BaS"] = "20 input a$\n30 print \"hello\";a$\n";
    assert(submit(R"(load "/tools/demo.BaS")") == NEED_INPUT && basicLastLine() == 30);
    assert(submit("run") == RUNNING && basicStep() == NEED_INPUT);
    basicSendInput("Mixed Case");
    assert(basicStep() == RUNNING && basicStep() == NEED_INPUT);

    BASIC_TDECK screen;
    screen.print(std::string(term::width, 'A').c_str());
    screen.print("\n\rβ");
    assert(screen.cell(term::width - 1, 0) == 'A' && screen.cell(0, 1) == U'β');
    for (int i = 0; i < screen.rows - 1; ++i) {
        screen.print("\n");
    }
    assert(screen.cell(0, 0) == U'β');
    screen.print((std::string(term::width, 'y') + "z").c_str());
    assert(screen.cell(term::width - 1, screen.rows - 2) == 'y' && screen.cell(0, screen.rows - 1) == 'z');
}
