// Which settings in the code a knob can take over, how far it would turn them,
// and the code with the knob in it and without it.

#pragma once

#include "language.hpp"
#include "text.hpp"

// The eight settings that every part shows under the code.
struct Knob {
    const char32_t* label;
    std::vector<Text> names;   // the first is used for new code
    double low, high, preset;
    bool logarithmic;

    double toAmount(double v) const {
        double a = logarithmic ? std::log(std::max(v, low) / low) / std::log(high / low) : (v - low) / (high - low);
        return std::clamp(a, 0.0, 1.0);
    }
    double toValue(double a) const {
        return logarithmic ? low * std::pow(high / low, a) : low + a * (high - low);
    }
    Text format(double v) const {
        char s[32];
        if (high >= 100) snprintf(s, sizeof s, "%d", v < 100 ? int(std::lround(v)) : int(std::lround(v / 10)) * 10);
        else {
            snprintf(s, sizeof s, "%.2f", v);
            string t = s;
            while (t.back() == '0') t.pop_back();       // .5 and 1, not 0.50 and 1.00
            if (t.back() == '.') t.pop_back();
            if (t.size() > 1 && t[0] == '0') t.erase(0, 1);
            return decode(t);
        }
        return decode(s);
    }
};

static const std::vector<Knob> KNOBS = {
    {U"lpf", {U"lpf", U"cutoff"}, 50, 10000, 2000, true},
    {U"res", {U"res", U"resonance", U"lpq"}, 0, 0.5, 0, false},
    {U"room", {U"room"}, 0, 1, 0, false},
    {U"size", {U"size", U"roomsize"}, 0, 1, 0, false},
    {U"gain", {U"gain", U"volume", U"vol"}, 0, 1.5, 1, false},
    {U"pan", {U"pan"}, 0, 1, 0.5, false},
    {U"speed", {U"speed"}, 0.25, 4, 1, true},
    {U"delay", {U"delay"}, 0, 0.9, 0, false},
};

// What the view of everything together turns, in "global".
static const std::vector<Knob> GLOBALS = {
    {U"compress", {U"compress"}, 0, 1, 0, false},
    {U"low", {U"low"}, -12, 12, 0, false},
    {U"mid", {U"mid"}, -12, 12, 0, false},
    {U"high", {U"high"}, -12, 12, 0, false},
};

// How long the others dip, in seconds. It is "release" under "sidechain control".
static const Knob DIP_LENGTH = {U"release", {U"release"}, .05, 1, .25, true};

// A setting that a knob can take over.
struct Socket {
    int line = 0;
    size_t from = 0, to = 0;                   // its word
    size_t at = 0, end = 0;                    // its number, or where that would go
    bool below = false;                        // a pattern: the knob goes on a line of its own under it
    Range range;
    double value = 0;
};

// How far a knob turns a setting of a part, when nobody has said so.
inline Range usualRange(const std::string& word, double value) {
    static const std::map<std::string, Range> OF_CHANGES = {
        {"hurry", {.25, 4}}, {"fast", {.25, 4}}, {"slow", {.25, 4}}, {"loopat", {.5, 8}}, {"swing", {2, 16}}, {"octave", {-3, 3}},
        {"transpose", {-12, 12}}, {"add", {-12, 12}}, {"echo", {1, 8}}, {"chop", {1, 16}}, {"striate", {1, 16}}, {"repeat", {1, 16}},
        {"ply", {1, 16}}, {"steps", {1, 16}}, {"shuffle", {1, 16}}, {"scramble", {1, 16}}, {"iter", {1, 8}}, {"every", {1, 8}},
        {"chunk", {1, 8}}, {"inside", {1, 8}}, {"early", {0, .5}}, {"late", {0, .5}}, {"length", {0, 2}}, {"sustain", {0, 2}},
        {"legato", {0, 2}}, {"clip", {0, 2}}};
    Range r{0, 1};
    auto known = OF_CHANGES.find(word);
    const Knob* knob = nullptr;
    for (auto* all : {&KNOBS, &GLOBALS}) for (const Knob& k : *all) if (std::find(k.names.begin(), k.names.end(), decode(word)) != k.names.end()) knob = &k;
    if (known != OF_CHANGES.end()) r = known->second;
    else if (knob) r = {knob->low, knob->high};
    else {
        auto control = CONTROLS.find(word);
        const Dial* dial = nullptr;
        if (control != CONTROLS.end())
            for (const Kind& k : kinds()) for (const Dial& d : k.dials) if (!dial && d.control == control->second.name) dial = &d;
        if (dial) r = {dial->low, dial->high};
        else if (std::fabs(value) > 1) r = {value < 0 ? 2 * value : 0, 2 * std::fabs(value)};
    }
    return {std::min(r.low, value), std::max(r.high, value)};
}

// The setting in a line of a block, or false. "taken" is the knob that has it already.
inline bool findSocket(const std::vector<std::string>& block, size_t n, Socket& s, int* taken = nullptr) {
    if (n == 0 || n >= block.size()) return false;
    const bool synth = block[0].compare(0, 6, "synth ") == 0;
    const bool scene = block[0].compare(0, 6, "scene ") == 0 && Compiler::partName(block[0]).empty();
    auto cut = [&](size_t i) { return block[i].substr(0, Compiler::comment(block[i])); };
    const bool global = cut(0).substr(0, cut(0).find(' ')) == "global";
    if (!synth && !scene && !global && Compiler::partName(block[0]).empty()) return false;
    if (scene) {                               // only what is under a part, not the parts
        size_t parts = std::string::npos;
        for (size_t i = 1; i < block.size() && parts == std::string::npos; i++) parts = cut(i).find_first_not_of(' ');
        if (cut(n).find_first_not_of(' ') == parts) return false;
    }
    const std::string l = cut(n);
    s = {};
    s.line = int(n);
    s.from = l.find_first_not_of(' ');
    if (s.from == std::string::npos || s.from == 0) return false;
    s.to = std::min(l.find(' ', s.from), l.size());
    const std::string word = l.substr(s.from, s.to - s.from);
    KnobText k;
    if (findKnob(l, k)) {
        if (taken) *taken = k.knob;
        return false;
    }
    s.at = std::min(l.find_first_not_of(' ', s.to), l.size());
    const bool empty = s.at == l.size();
    if (empty) s.at = s.end = s.to;
    else s.end = std::min(l.find(' ', s.at), l.size());

    if (synth) {
        size_t outer = 0, own = 0;             // the module this line is in
        for (size_t i = 1; i <= n; i++) {
            const std::string line = cut(i);
            const size_t indent = line.find_first_not_of(' ');
            if (indent == std::string::npos) continue;
            if (!outer) outer = indent;
            if (indent == outer) own = i;
        }
        const std::string line = own ? cut(own) : "";
        const Kind* kind = own ? kindOf(line.substr(outer, line.find(' ', outer) - outer)) : nullptr;
        if (!kind) return false;
        const Dial* dial = nullptr;
        if (own == n) { if (!kind->bare) dial = &kind->dials[0]; }
        else for (size_t i = kind->bare ? 0 : 1; i < kind->dials.size(); i++) if (kind->dials[i].word == word) dial = &kind->dials[i];
        if (!dial || dial->curve == Dial::CHOICE || dial->word == "n") return false;
        s.range = {dial->low, dial->high};
        s.value = dial->preset;
        if (empty) return true;
        const Atom a(l.substr(s.at, s.end - s.at));
        s.value = a.number;
        return a.numeric;
    }

    static const std::set<std::string> NEVER = {"orbit", "channel", "cut", "lock", "loop", "nudge", "n", "slice", "mask", "euclid", "rhythm"};
    const auto control = CONTROLS.find(word);
    const bool sets = global ? std::find(std::begin(Global::WORDS), std::end(Global::WORDS), word) != std::end(Global::WORDS) : control != CONTROLS.end() && control->second.number;
    if (empty || NEVER.count(word) || !(sets || CHANGES.count(word) || BLOCKS.count(word))) return false;
    const bool factor = sets && (l[s.at] == '*' || l[s.at] == '+') && s.at + 1 < l.size() && l[s.at + 1] == ' ';
    const char by = l[s.at];
    if (factor) {
        s.at = std::min(l.find_first_not_of(' ', s.at + 1), l.size());
        s.end = std::min(l.find(' ', s.at), l.size());
    }
    const Atom a(l.substr(s.at, s.end - s.at));
    if (a.numeric && l.find_first_not_of(' ', s.end) == std::string::npos) {
        s.value = a.number;
        s.range = factor && by == '*' ? Range{std::min(0.0, a.number), std::max(2.0, a.number)} : usualRange(word, a.number);
        return true;
    }
    if (!sets || factor || global || (word == "sidechain" && !a.numeric && a.word == "control")) return false;
    // A pattern stays as it is, and the knob turns all of it up and down.
    const std::string& name = control->second.name;
    s.below = true;
    s.value = 1;
    s.range = name == "cutoff" || name == "hcutoff" || name == "bandf" || name == "speed" ? Range{.25, 4} : Range{0, 2};
    return true;
}

// The block with the knob in it.
inline std::vector<std::string> plugged(std::vector<std::string> block, const Socket& s, int knob) {
    const std::string number = writeNumber(s.value), ends = s.range == Range{} ? "" : " " + writeNumber(s.range.low) + " to " + writeNumber(s.range.high);
    const std::string text = "knob " + std::to_string(knob) + ends + " at " + number;
    std::string& l = block[size_t(s.line)];
    if (s.below) block.insert(block.begin() + s.line + 1, l.substr(0, s.to) + " * " + text);
    else l.replace(s.at, s.end - s.at, (s.at == s.to ? " " : "") + text);
    return block;
}

// A line without its knob: the value stays where the knob had it.
inline std::string unplugged(std::string line, const KnobText& k, double value) {
    size_t to = k.to;
    if (line.compare(to, 7, " steps ") == 0) to = std::min(line.find(' ', to + 7), line.size());
    return line.replace(k.word, to - k.word, writeNumber(value));
}
