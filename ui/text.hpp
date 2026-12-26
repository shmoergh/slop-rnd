// Text as the editor keeps it, one element per character, and as it is in files.

#pragma once

#include <chrono>
#include <string>
#include <vector>

using std::string;
using Text = std::u32string;

inline double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

inline Text decode(const string& s) {
    Text out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        char32_t v = extra == 3 ? c & 7 : extra == 2 ? c & 15 : extra == 1 ? c & 31 : c;
        for (int k = 1; k <= extra && i + k < s.size(); k++) v = v << 6 | (s[i + k] & 63);
        out += v;
        i += extra + 1;
    }
    return out;
}

inline string encode(const Text& s) {
    string out;
    for (char32_t c : s) {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) {
            out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63));
        } else {
            out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63));
            out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63));
        }
    }
    return out;
}

// One byte per character, so that columns are the same for the language.
inline string plain(const Text& s) {
    string out;
    for (char32_t c : s) out += c < 0x7F ? char(c) : '\x7F';
    return out;
}

inline std::vector<string> plainLines(const Text& code) {
    std::vector<string> out;
    for (size_t at = 0; at < code.size();) {
        size_t end = std::min(code.find(U'\n', at), code.size());
        out.push_back(plain(code.substr(at, end - at)));
        at = end + 1;
    }
    return out;
}

inline bool blank(const Text& s) { return s.find_first_not_of(U" \t") == Text::npos; }
