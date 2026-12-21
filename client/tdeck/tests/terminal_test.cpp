#include "../src/endpoint.hpp"
#include "../src/terminal.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace term;
int main(int argc, char** argv) {
    static_assert(margin + (footer + 1) * cellHeight + margin == 320);
    assert(endpointURL("https://server:8443/chat") == "https://server:8443/chat/index.php");
    assert(endpointURL("https://server/chat/index.php") == endpointURL("https://server/chat/"));
    assert(endpointURL("https://server") == "https://server/index.php");
    for (auto bad : { "http://server", "https:///folder", "https://host:99999",
                      "https://host:?q", "https://u@host", "https://host/#x" }) {
        assert(endpointURL(bad).empty());
    }
    Page p;
    std::string wire = "g\tROOM\035h\troom_id\t9\035i\tName\tname\tGrüße\035n\035"
                       "I\tText\tbody\ta\nb\035n\035b\tFlag\tflag\t0\035n\035d\tD"
                       "ay\tday\t\035n\035"
                       "t\tTime\tclock\t\035n\035c\tOne\tTwo\035c\t2\t3\035>"
                       "\035T\tWords\035n\035"
                       "a\top=send&room_id=9\tSend\035s\tlocal\t42\035-\035";
    assert(p.parse(wire));
    assert(p.values.at("room_id") == "9");
    assert(!p.values.count("flag"));
    auto index = p.shortcut('N');
    assert(index >= 0 && p.records[index].op == 'i');
    auto ctrl = p.controls.front();
    assert(p.hit(ctrl.keyX, ctrl.row) == index);
    assert(p.cell(ctrl.keyX, ctrl.row) == (inverse | 'N'));
    p.values["name"] = std::string(200, 'x');
    p.layout();
    assert(p.values["name"].size() == 200);
    for (auto invalid :
         { "T\tx", "a\tshort\035", "T\t\300\257\035", "n\tbad\035", "z\035" }) {
        assert(!p.parse(invalid) && p.values.at("name").size() == 200);
    }
    Text t;
    assert(decode("é雪😀", t) && t.size() == 3 && encode(t) == "é雪😀");
    assert(!decode("\355\240\200", t));
    assert(!decode("\364\220\200\200", t));
    assert(form({
               { "route", "op=read&room_id=3" },
               {  "text",              "ü +%" }
    })
           == "route=op%3Dread%26room_id%3D3&text=%C3%BC%20%2B%25");
    assert(p.parse("g\tTest\035a\tone\tYes\035h\tid\t1\035a\ttwo\tNo\035a\tthree\tGo\035a\tfour\tLonger label\035n\035a\tfive\tX\035n\035n\035a\tsix\tY\035"));
    assert(p.controls[0].row == p.controls[1].row);
    assert(p.controls[2].row == p.controls[0].row);
    assert(p.controls[1].x == p.controls[0].x + p.controls[0].length + 1);
    assert(p.controls[3].row == p.controls[2].row + 1);
    assert(p.controls[4].row == p.controls[3].row + 1);
    assert(p.controls[5].row == p.controls[4].row + 2);
    assert(p.shortcut('N') == int(p.controls[1].record));
    assert(p.parse("a\tfirst\tplans\035n\035a\tsecond\t 📁 Projects\035n\035a\tthird\tQuit\035n\035a\tfourth\t123\035"));
    const std::string keys = "PAWE";
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto& control = p.controls[i];
        assert(p.shortcut(keys[i]) == int(control.record));
        assert((p.cell(control.keyX, control.row) & ~inverse) == char32_t(keys[i]));
    }
    assert(p.shortcut('Q') == -1);
    Page help;
    assert(help.parse("a\thelp\t ? Help\035"));
    assert(help.shortcut('H') == 0);
    assert(help.cell(help.controls[0].keyX, help.controls[0].row) == U'H');
    Page large;
    large.textSize.large = true;
    assert(large.parse("T\t123456789012345abc\035n\035a\thelp\t ? Help\035n\035"
                       "g\tTest\035i\tA long field name\tfield\tHello\035n\035"
                       "c\tOne\tTwo\tThree\tFour\tFive\tSix\tSeven\035"));
    assert(large.textSize.columns() == 15 && large.textSize.rows() == 8);
    assert(large.cell(14, 0) == U'5' && large.cell(0, 1) == U'a');
    assert(large.cell(15, 0) == U' ');
    assert(large.shortcut('H') == int(large.controls.front().record));
    const auto& helpButton = large.controls.front();
    assert(large.cell(helpButton.keyX, helpButton.row) == U'H');
    assert(large.cell(helpButton.x, helpButton.row) == U'🯩');
    assert(large.cell(helpButton.x + helpButton.length - 1, helpButton.row) == U'🯫');
    assert(Text(large.cells.begin(), large.cells.end()).find(U"Seven") != Text::npos);
    large.scroll(1);
    assert(large.offset == std::min(8, large.lastOffset()));
    assert(large.parse("g\tGroup\035a\tlong\tLong button label\035n\035"
                       "T\t123456789012345\035n\035"));
    assert(large.cell(0, 0) == U'╒' && large.cell(14, 0) == U'╕');
    assert(large.cell(0, 1) == U'🯩' && large.cell(1, 1) == U'L');
    assert(large.cell(2, 1) == (U'L' | inverse));
    assert(large.cell(13, 1) == U'🯫');
    assert(large.cell(0, 2) == U' ' && large.cell(1, 2) == U' ');
    assert(large.cell(2, 2) == U'🯩' && large.cell(8, 2) == U'🯫');
    assert(large.cell(0, 3) == U'1' && large.cell(14, 3) == U'5');
    assert(large.cell(0, 4) == U'└' && large.cell(14, 4) == U'┘');
    p.offset = 1;
    assert(p.shortcut('P') == int(p.controls[1].record));
    assert((p.cell(p.controls[1].keyX, 0) & ~inverse) == U'P');
    wire.clear();
    for (int i = 0; i < 1000; ++i) {
        wire += "a\top=open\tA long action label\035n\035";
    }
    assert(p.parse(wire) && p.clipped && p.cells.size() == width * maxRows);
    assert(large.parse(wire) && large.clipped && large.cells.size() == size_t(15 * maxRows));
    p.scroll(1);
    assert(p.offset == height && p.shortcut('A') > 0 && p.shortcut('P') > 0);
    p.scroll(-1);
    assert(!p.offset);
    p.scroll(-1);
    assert(p.offset == maxRows - height);
    p.scroll(1);
    assert(!p.offset);
    Keyboard k;
    assert(!k.press(31));
    assert(k.press(10) == 'Q' && k.press(10) == 'q');
    k.press(30);
    assert(k.press(34) == '0');
    k.press(30);
    assert(k.press(23) == '.');
    k.press(32);
    assert(k.press(11) == 27);
    // Sym stays latched for repeated cursor movements.
    assert(k.press(21) == ok);
    k.press(30);
    assert(k.press(21) == lock);
    assert(!k.alt && !k.sym);
    k.press(30);
    assert(k.press(21) == lock);
    k.german = true;
    k.press(34);
    assert(k.press(4) == U'ü');
    k.press(30);
    assert(k.press(32) == picker);
    assert(!k.sym && !k.alt);
    using InputMode = Keyboard::InputMode;
    Keyboard numeric;
    assert(numeric.press(9, InputMode::BasicNumber) == '1');
    assert(numeric.press(34, InputMode::BasicNumber) == '0');
    numeric.press(30, InputMode::BasicNumber);
    assert(numeric.press(8, InputMode::BasicNumber) == 'e');
    assert(numeric.press(8, InputMode::BasicNumber) == '2');
    numeric.press(30, InputMode::BasicNumber);
    numeric.press(30, InputMode::BasicNumber);
    assert(numeric.press(21, InputMode::BasicNumber) == '\r');
    assert(!numeric.alt && !numeric.altlock);
    numeric.press(30, InputMode::Basic);
    assert(numeric.press(21, InputMode::Basic) == '\r');
    numeric.press(30);
    assert(numeric.press(21) == lock);
    Editor e;
    Editor largeEditor;
    largeEditor.textSize.large = true;
    largeEditor.multi = true;
    largeEditor.text = U"123456789012345abcdefghijklmno";
    largeEditor.cursor = 3;
    largeEditor.key(down);
    assert(largeEditor.cursor == 18 && largeEditor.rowStart(1) == 15);
    largeEditor.key(up);
    assert(largeEditor.cursor == 3 && largeEditor.rowEnd(0) == 15);
    e.multi = true;
    e.text  = U"abc\nü";
    e.key(right);
    e.key('Z');
    assert(e.text == U"aZc\nü");
    e.key(insertSpace);
    assert(e.text == U"aZ c\nü");
    e.key(8);
    e.key(down);
    assert(e.cursor == 5);
    e.key(insertLine);
    assert(e.text == U"aZc\n\nü");
    e.key(8);
    assert(e.text == U"aZc\nü");
    if (argc > 1) {
        std::ifstream input(argv[1], std::ios::binary);
        std::string data { std::istreambuf_iterator<char>(input), { } };
        assert(p.parse(data));
        assert(p.values.at("room_id") == "17" && p.values.at("title") == "Tea 🫖");
        assert(p.records.front().op == 'g' && p.controls.size() == 5);
        assert(p.controls[2].row == p.controls[3].row);
        assert(p.controls[4].row == p.controls[3].row + 1);
        assert(std::find(p.cells.begin(), p.cells.end(), U'╰') != p.cells.end());
    }
    std::cout << "Terminal checks passed\n";
}
