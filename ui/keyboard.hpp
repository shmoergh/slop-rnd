// Ordinary USB and Bluetooth keyboards, read directly from the kernel. A
// terminal can't tell Ctrl+Enter from Enter, or that a key was let go. The left
// Alt does the same as Ctrl, the right one types more signs.
//
// Which sign is on which key depends on the country, so the layouts are here.

#pragma once

#include "text.hpp"

#include <map>
#include <string>
#include <vector>

struct KeyPress {
    enum Code { ESCAPE = 1, BACKSPACE = 14, TAB = 15, ENTER = 28, SPACE = 57, F1 = 59, F10 = 68, F11 = 87, F12 = 88, PAD_ENTER = 96, MUTE = 113, QUIETER = 114, LOUDER = 115,
                HOME = 102, UP = 103, PAGE_UP = 104, LEFT = 105, RIGHT = 106, END = 107, DOWN = 108, PAGE_DOWN = 109, DELETE = 111 };
    int code = 0;
    double at = 0;                            // when, in seconds
    char32_t sign = 0;                        // what it types, or 0
    char32_t base = 0;                        // the same without shift, for shortcuts
    bool down = false, repeat = false, ctrl = false, shift = false;

    int function() const { return code >= F1 && code <= F10 ? code - F1 + 1 : code == F11 ? 11 : code == F12 ? 12 : 0; }
};

// The signs in the order of the keys: 13 from the one left of 1, 12 from Q, 12
// from A, 11 from the one right of the left shift.
struct Layout { Text base, shift, alt; };

inline const std::map<string, Layout>& layouts() {
    static const std::map<string, Layout> all = {
        {"us", {U"`1234567890-=" U"qwertyuiop[]" U"asdfghjkl;'\\" U"<zxcvbnm,./",
                U"~!@#$%^&*()_+" U"QWERTYUIOP{}" U"ASDFGHJKL:\"|" U">ZXCVBNM<>?",
                U"             " U"            " U"            " U"           "}},
        {"uk", {U"`1234567890-=" U"qwertyuiop[]" U"asdfghjkl;'#" U"\\zxcvbnm,./",
                U"¬!\"£$%^&*()_+" U"QWERTYUIOP{}" U"ASDFGHJKL:@~" U"|ZXCVBNM<>?",
                U"¦   €        " U"  é   úíó   " U"á           " U"           "}},
        {"de", {U"^1234567890ß´" U"qwertzuiopü+" U"asdfghjklöä#" U"<yxcvbnm,.-",
                U"°!\"§$%&/()=?`" U"QWERTZUIOPÜ*" U"ASDFGHJKLÖÄ'" U">YXCVBNM;:_",
                U"  ²³   {[]}\\ " U"@ €        ~" U"            " U"|      µ   "}},
        {"hu", {U"0123456789öüó" U"qwertzuiopőú" U"asdfghjkléáű" U"íyxcvbnm,.-",
                U"§'\"+!%/=()ÖÜÓ" U"QWERTZUIOPŐÚ" U"ASDFGHJKLÉÁŰ" U"ÍYXCVBNM?:_",
                U" ~ˇ^˘°˛`˙´˝¨¸" U"\\|Ä   €Í  ÷×" U"äđĐ[] íłŁ$ß¤" U"<>#&@{}<;>*"}},
    };
    return all;
}

// What a key types, or 0. The codes are the kernel's.
inline char32_t signOf(const Layout& l, int code, bool shift, bool alt, bool caps) {
    static const string PAD = "789-456+1230.";
    int at = code == 41 ? 0 : code >= 2 && code <= 13 ? code - 1 : code >= 16 && code <= 27 ? code - 16 + 13 : code >= 30 && code <= 40 ? code - 30 + 25
           : code == 43 ? 36 : code == 86 ? 37 : code >= 44 && code <= 53 ? code - 44 + 38 : -1;
    if (code == KeyPress::SPACE) return U' ';
    if (code == 55) return U'*';
    if (code == 98) return U'/';
    if (code >= 71 && code <= 83) return char32_t(PAD[size_t(code - 71)]);
    if (at < 0) return 0;
    if (alt) return l.alt[size_t(at)] == U' ' ? 0 : l.alt[size_t(at)];
    const char32_t small = l.base[size_t(at)];
    const bool letter = (small >= U'a' && small <= U'z') || (small >= 0xE0 && small < 0x180 && small != U'ß');
    return (letter && caps ? !shift : shift) ? l.shift[size_t(at)] : small;
}

// Only for testing, see volumeKnob in devices.hpp.
// How far one click of a volume knob turns one of ours. Quick clicks go further, and
// with shift they are small. Slowly it takes 80 clicks from end to end, quickly 25.
class Clicks {
public:
    double read(double at, bool up, bool fine) {
        const double since = at - last;
        last = at;
        const double step = fine ? .0025 : since < .04 ? .04 : since < .09 ? .025 : .0125;
        return up ? step : -step;
    }

private:
    double last = -1e9;
};

// Follows the keys that are down and says what each event means.
class KeyReader {
public:
    string layout = "us";

    KeyPress read(int code, int value) {      // value: 0 up, 1 down, 2 repeat
        const bool on = value != 0;
        switch (code) {
            case 29: case 56: case 97: case 125: case 126: hold(ctrl, code, on); break;
            case 42: case 54: hold(shift, code, on); break;
            case 100: alt = on; break;
            case 58: if (value == 1) caps = !caps; break;
        }
        auto it = layouts().find(layout);
        const Layout& l = it == layouts().end() ? layouts().at("us") : it->second;
        KeyPress k;
        k.code = code;
        k.down = on;
        k.repeat = value == 2;
        k.ctrl = !ctrl.empty();
        k.shift = !shift.empty();
        k.sign = signOf(l, code, k.shift, alt, caps);
        k.base = signOf(l, code, false, false, false);
        return k;
    }
    void forget() { ctrl.clear(); shift.clear(); alt = false; }

private:
    std::vector<int> ctrl, shift;             // left and right can be down at once
    bool alt = false, caps = false;

    static void hold(std::vector<int>& keys, int code, bool on) {
        keys.erase(std::remove(keys.begin(), keys.end(), code), keys.end());
        if (on) keys.push_back(code);
    }
};
