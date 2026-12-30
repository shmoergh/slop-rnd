// The slop2 language: reads the code of one part and makes a pattern of it.
// docs/language.md describes it for people who play.
//
// Every line is a word and its value. Lines indented under another line belong
// to it. Code arrives as lines with one byte per character, so that columns
// are the same here and on the screen.

#pragma once

#include "patch.hpp"

#include <sstream>

// What a line such as "key 3 mute bass" makes F3 do.
struct Key {
    int number = 0;                            // 2 to 12
    std::string action;                        // mute, solo, run, scene, hold, tap, type, play or stop
    std::string part;                          // the part or scene it is about, or the text to type. Empty for all.
    Change hold;                               // what happens to the parts while it is held
};

// "scene drop": the parts that play in it, and what it does to them.
struct Scene {
    struct Part { std::string name; int line = 0, column = 0; bool changes = false; Change change; };
    std::string name;
    std::vector<Part> parts;
};

struct Program {
    std::shared_ptr<const Key> key;
    std::shared_ptr<const Scene> scene;
    std::string part;                          // empty for a tempo or a synth
    std::shared_ptr<const Patch> patch;        // a synth
    double tempo = 0;                          // beats per minute, 0 when not given
    std::string scale;                         // "a minor", for every part without its own
    Global global;                             // what is done to everything together
    Pattern pattern;
    std::set<std::string> sounds;
};

// ---------------------------------------------------------------- Notes

static const std::map<std::string, std::vector<int>> SCALES = {
    {"major", {0, 2, 4, 5, 7, 9, 11}}, {"minor", {0, 2, 3, 5, 7, 8, 10}},
    {"ionian", {0, 2, 4, 5, 7, 9, 11}}, {"dorian", {0, 2, 3, 5, 7, 9, 10}}, {"phrygian", {0, 1, 3, 5, 7, 8, 10}},
    {"lydian", {0, 2, 4, 6, 7, 9, 11}}, {"mixolydian", {0, 2, 4, 5, 7, 9, 10}}, {"aeolian", {0, 2, 3, 5, 7, 8, 10}},
    {"locrian", {0, 1, 3, 5, 6, 8, 10}}, {"harmonicminor", {0, 2, 3, 5, 7, 8, 11}},
    {"melodicminor", {0, 2, 3, 5, 7, 9, 11}}, {"harmonicmajor", {0, 2, 4, 5, 7, 8, 11}},
    {"majorpentatonic", {0, 2, 4, 7, 9}}, {"pentatonic", {0, 2, 4, 7, 9}}, {"minorpentatonic", {0, 3, 5, 7, 10}},
    {"blues", {0, 3, 5, 6, 7, 10}}, {"wholetone", {0, 2, 4, 6, 8, 10}},
    {"diminished", {0, 2, 3, 5, 6, 8, 9, 11}}, {"hungarianminor", {0, 2, 3, 6, 7, 8, 11}},
    {"phrygiandominant", {0, 1, 4, 5, 7, 8, 10}}, {"hirajoshi", {0, 2, 3, 7, 8}}, {"insen", {0, 1, 5, 7, 10}},
    {"chromatic", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
};

static const std::map<std::string, std::vector<int>> CHORDS = {
    {"", {0, 4, 7}}, {"maj", {0, 4, 7}}, {"m", {0, 3, 7}}, {"min", {0, 3, 7}}, {"-", {0, 3, 7}},
    {"5", {0, 7}}, {"6", {0, 4, 7, 9}}, {"m6", {0, 3, 7, 9}}, {"69", {0, 4, 7, 9, 14}}, {"7", {0, 4, 7, 10}},
    {"maj7", {0, 4, 7, 11}}, {"M7", {0, 4, 7, 11}}, {"^7", {0, 4, 7, 11}}, {"^", {0, 4, 7, 11}},
    {"m7", {0, 3, 7, 10}}, {"min7", {0, 3, 7, 10}}, {"-7", {0, 3, 7, 10}}, {"mmaj7", {0, 3, 7, 11}},
    {"9", {0, 4, 7, 10, 14}}, {"maj9", {0, 4, 7, 11, 14}}, {"^9", {0, 4, 7, 11, 14}}, {"m9", {0, 3, 7, 10, 14}},
    {"add9", {0, 4, 7, 14}}, {"madd9", {0, 3, 7, 14}}, {"11", {0, 4, 7, 10, 14, 17}}, {"m11", {0, 3, 7, 10, 14, 17}},
    {"13", {0, 4, 7, 10, 14, 21}}, {"m13", {0, 3, 7, 10, 14, 21}}, {"7b9", {0, 4, 7, 10, 13}}, {"7#9", {0, 4, 7, 10, 15}},
    {"dim", {0, 3, 6}}, {"dim7", {0, 3, 6, 9}}, {"m7b5", {0, 3, 6, 10}}, {"aug", {0, 4, 8}}, {"+", {0, 4, 8}},
    {"aug7", {0, 4, 8, 10}}, {"sus2", {0, 2, 7}}, {"sus4", {0, 5, 7}}, {"sus", {0, 5, 7}}, {"7sus4", {0, 5, 7, 10}},
};

// "c#", "eb": 0 to 11 and how many letters that took, or 0 when it is no note.
inline size_t readNoteName(const std::string& s, int& semitone) {
    static const int steps[] = {9, 11, 0, 2, 4, 5, 7};
    if (s.empty()) return 0;
    int letter = (s[0] | 32) - 'a';
    if (letter < 0 || letter > 6) return 0;
    semitone = steps[letter];
    size_t i = 1;
    for (; i < s.size() && (s[i] == '#' || s[i] == 'b'); i++) semitone += s[i] == '#' ? 1 : -1;
    return i;
}

// "a1", "c#4": middle c is c4. Without a number it is octave 3.
inline bool readNote(const std::string& s, double& midi) {
    int semitone;
    size_t i = readNoteName(s, semitone);
    if (!i) return false;
    Atom octave(s.substr(i));
    if (i < s.size() && (!octave.numeric || octave.number != std::floor(octave.number))) return false;
    midi = semitone + 12 * ((i < s.size() ? octave.number : 3) + 1);
    return true;
}

inline bool readChord(const std::string& s, std::vector<double>& midi) {
    int semitone;
    size_t i = readNoteName(s, semitone);
    // "bb7" is b flat; "b" followed by a chord name wins otherwise.
    while (i > 1 && !CHORDS.count(s.substr(i))) semitone += s[--i] == '#' ? -1 : 1;
    auto it = i ? CHORDS.find(s.substr(i)) : CHORDS.end();
    if (it == CHORDS.end()) return false;
    midi.clear();
    for (int step : it->second) midi.push_back(48 + semitone + step);
    return true;
}

// Which keys an event plays. Everything about pitch is worked out only here,
// so the lines that set it can come in any order. False for no pitch at all.
inline bool pitches(const Controls& c, std::vector<double>& midi) {
    midi.clear();
    auto get = [&](const char* name) { auto it = c.find(name); return it == c.end() ? nullptr : &it->second; };
    const Atom *note = get("note"), *chord = get("chord"), *root = get("root"), *mode = get("mode");
    double add = numberOr(c, "add", 0), shift = 12 * numberOr(c, "octave", 0) + numberOr(c, "transpose", 0), base = 60;
    if (root && !root->numeric) readNote(root->word, base);
    else if (root) base = root->number;
    double named;
    if (note && !note->numeric && readNote(note->word, named)) midi = {named + add};
    else if (chord) {
        std::vector<double> keys;
        readChord(chord->word, keys);
        if (note) {                                            // numbers pick the notes of the chord
            int i = int(std::floor(note->number + add)), size = int(keys.size());
            midi = {keys[size_t(modulo(i, size))] + 12 * std::floor(double(i) / size)};
        } else for (double k : keys) midi.push_back(k + add);
    } else if (note || root || get("add")) {
        double v = (note ? note->number : 0) + add;
        auto scale = mode ? SCALES.find(mode->word) : SCALES.end();
        if (scale != SCALES.end()) {
            int i = int(std::floor(v)), size = int(scale->second.size());
            v = scale->second[size_t(modulo(i, size))] + 12 * std::floor(double(i) / size);
        }
        midi = {base + v};
    } else if (shift != 0) midi = {60};
    for (double& m : midi) m += shift;
    return !midi.empty();
}

// ---------------------------------------------------------------- Words

struct Control { std::string name; bool number; };

// What can be set on a sound: our word, then the name the sound engine uses.
static const std::map<std::string, Control> CONTROLS = [] {
    std::map<std::string, Control> all;
    for (const char* same : {"gain", "pan", "speed", "accelerate", "begin", "end", "cut", "legato", "attack", "hold", "decay",
                             "release", "room", "dry", "delay", "delaytime", "delayfeedback", "crush", "coarse", "shape",
                             "squiz", "triode", "krush", "kcutoff", "octer", "octersub", "octersubsub", "ring", "ringf", "ringdf",
                             "distort", "hbrick", "lbrick", "comb", "smear", "scram", "binshift", "freeze", "waveloss",
                             "enhance", "partials", "phaserrate", "phaserdepth", "tremolorate", "tremolodepth",
                             "leslie", "lrate", "lsize", "voice", "detune", "slide", "semitone", "resonance", "cutoff",
                             "hcutoff", "hresonance", "bandf", "bandq", "djf", "orbit", "channel", "overgain", "overshape",
                             "loop", "lock", "nudge", "n", "fshift", "fshiftnote", "fshiftphase", "velocity", "expression",
                             "pitch1", "pitch2", "pitch3", "lfo", "rate", "sustain", "size", "compress", "sidechain"})
        all[same] = {same, true};
    for (auto& also : std::map<std::string, std::string>{
             {"lpf", "cutoff"}, {"lpq", "resonance"}, {"res", "resonance"}, {"hpf", "hcutoff"}, {"hpq", "hresonance"},
             {"bpf", "bandf"}, {"bpq", "bandq"}, {"roomsize", "size"}, {"length", "sustain"}, {"clip", "legato"},
             {"vol", "gain"}, {"volume", "gain"}, {"feedback", "delayfeedback"}, {"drive", "shape"}, {"dist", "distort"}})
        all[also.first] = {also.second, true};
    all["vowel"] = {"vowel", false};
    all["unit"] = {"unit", false};
    return all;
}();

// Lines that take other lines under them, and what those lines then do.
static const std::set<std::string> BLOCKS = {"every", "sometimes", "often", "rarely", "chance", "bars", "when", "off",
                                             "layer", "right", "chunk", "inside"};
// Settings that take a few more under them, and what the sound engine calls those.
static const std::map<std::string, std::map<std::string, std::string>> DETAILS = {
    {"compress", {{"attack", "compattack"}, {"release", "comprelease"}}}, {"sidechain", {{"release", "siderelease"}}}};
static const std::set<std::string> CHANGES = {
    "fast", "slow", "hurry", "reverse", "rev", "palindrome", "early", "late", "swing", "repeat", "ply", "iter", "drop", "echo", "chop",
    "striate", "mute", "solo", "slice", "steps", "linger", "shuffle", "scramble", "mask", "loopat", "octave", "transpose", "add"};
static const std::set<std::string> SOURCES = {"sound", "notes", "note", "chords", "chord", "n", "rhythm", "euclid", "scale", "root"};
static const std::set<std::string> MOVEMENTS = {"sine", "cosine", "saw", "isaw", "tri", "square", "rand", "drift", "knob"};

// ". hurry?" for hury, or nothing
inline std::string didYouMean(const std::string& word) {
    std::vector<std::string> all;
    for (auto* words : {&SOURCES, &CHANGES, &BLOCKS}) all.insert(all.end(), words->begin(), words->end());
    for (auto& c : CONTROLS) all.push_back(c.first);
    return guess(word, all);
}

// ---------------------------------------------------------------- Values

// Reads what comes after a word, such as "bd*4 [~ cp] <a b>".
class Reader {
public:
    using Check = std::function<std::string(const Atom&)>;    // says what is wrong with a value, or nothing

    Reader(const std::string& text, int line, size_t from, size_t to, int& seed, Check check)
        : s(text), line(line), i(from), end(to), seed(seed), check(std::move(check)) {}

    // All of it as one bar.
    Pattern all() {
        Pattern p = movementHere() ? readMovement() : group("");
        if (i < end) fail(std::string("I don't expect ") + s[i] + " here", i);
        return p;
    }

    // Each piece on its own, for words with several settings.
    std::vector<Pattern> pieces() {
        std::vector<Pattern> out;
        if (movementHere()) return {all()};
        for (const Part& p : readSteps("")) for (int k = 0; k < p.times; k++) out.push_back(p.pattern);
        if (i < end) fail(std::string("I don't expect ") + s[i] + " here", i);
        return out;
    }

    [[noreturn]] void fail(const std::string& text, size_t at) const { throw Mistake{text, line, int(at)}; }

    static bool wordy(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr(".#^+-'_", c);
    }

private:
    const std::string& s;
    int line;
    size_t i, end;
    int& seed;
    Check check;
    int depth = 0;

    struct Part { Pattern pattern; Frac weight = 1; int times = 1; };

    void space() { while (i < end && s[i] == ' ') i++; }
    bool at(char c) const { return i < end && s[i] == c; }
    bool dots() const { return i + 1 < end && s[i] == '.' && s[i + 1] == '.'; }

    std::string word() {
        size_t from = i;
        while (i < end && s[i] && wordy(s[i]) && !dots()) i++;
        return s.substr(from, i - from);
    }

    // ---- movements: sine 200 to 900 over 8 steps 16

    bool movementHere() {
        space();
        size_t from = i;
        std::string w = word();
        i = from;
        return MOVEMENTS.count(w) > 0;
    }

    double number(const char* after) {
        space();
        size_t from = i;
        Atom a(word());
        if (!a.numeric) fail(std::string("a number should follow ") + after, from);
        return a.number;
    }

    // knob 1 200 to 4000 at 900
    Pattern readKnob() {
        KnobText k;
        findKnob(s.substr(0, end), k);
        if (!k.wrong.empty()) fail(k.wrong, k.wrongAt);
        i = k.to;
        space();
        double steps = 0;
        if (s.compare(i, 6, "steps ") == 0 && i < end) { word(); steps = number("steps"); }
        const int use = knobs.use(k.knob, k.range), knob = k.knob;
        const Range range = k.range;
        Pattern p = withEvents(movement([](double) { return 0; }), [=](Event& e) {
            e.atom = Atom(range.value(knobs.at(knob)));
            e.atom.live = use;
        });
        p.moving = true;
        if (steps <= 0) return p;
        if (steps > 256) throw TooMuch();
        return sample(fast(Frac::of(steps), pure(Atom(1))), p, [](Event& e, const Event& o) { e.atom = o.atom; });
    }

    Pattern readMovement() {
        if (s.compare(i, 5, "knob ") == 0 || s.compare(i, end - i, "knob") == 0) return readKnob();
        std::string name = word();
        double low = 0, high = 1, bars = 1, steps = 0;
        for (space(); i < end; space()) {
            size_t from = i;
            std::string w = word();
            if (Atom(w).numeric) {
                low = Atom(w).number;
                space();
                size_t next = i;
                if (word() != "to") fail("a movement needs two ends, like: " + name + " " + w + " to 900", next);
                high = number("to");
            } else if (w == "over") bars = number("over");
            else if (w == "steps") steps = number("steps");
            else fail("after " + name + " I know: 200 to 900, over 8, steps 16", from);
        }
        if (bars <= 0) fail("over needs a number above 0", i);
        int own = ++seed;
        Pattern p = movement([=](double t) {
            double x = t / bars, turn = x - std::floor(x), v;
            const double circle = 6.283185307179586;
            if (name == "sine") v = 0.5 + 0.5 * std::sin(circle * turn);
            else if (name == "cosine") v = 0.5 + 0.5 * std::cos(circle * turn);
            else if (name == "saw") v = turn;
            else if (name == "isaw") v = 1 - turn;
            else if (name == "tri") v = turn < 0.5 ? turn * 2 : 2 - turn * 2;
            else if (name == "square") v = turn < 0.5 ? 0 : 1;
            else if (name == "rand") v = chance(Frac::of(x), own);
            else v = drift(x, own);
            return low + v * (high - low);
        });
        p.moving = true;
        if (steps <= 0) return p;
        if (steps > 256) throw TooMuch();
        return sample(fast(Frac::of(steps), pure(Atom(1))), p, [](Event& e, const Event& o) { e.atom = o.atom; });
    }

    // ---- rhythms

    Pattern element() {
        size_t from = i;
        if (++depth > 40) fail("too many brackets", i);
        char c = s[i];
        Pattern p;
        if (c == '[' || c == '<' || c == '{') {
            const char* close = c == '[' ? "]" : c == '<' ? ">" : "}";
            i++;
            p = group(close);
            if (!at(*close)) fail(std::string("this ") + c + " is never closed with " + close, from);
            i++;
            if (c == '{') {
                Frac pace(steps);
                if (at('%')) {
                    i++;
                    pace = Frac::of(number("%"));
                }
                p = fast(pace, p);
            }
        } else if (c == '~' || (c == '-' && (i + 1 >= end || !wordy(s[i + 1])))) i++;
        else {
            std::string w = word();
            if (w.empty()) fail(std::string("I don't expect ") + c + " here", i);
            Atom a(w);
            if (check) {
                std::string wrong = check(a);
                if (!wrong.empty()) fail(wrong, from);
            }
            p = pure(a, {{line, int(from), int(i)}});
        }
        depth--;
        return p;
    }

    // A number, or a pattern of numbers, after * and the like.
    Pattern factor(const char* after) {
        space();
        size_t from = i;
        if (i >= end) fail(std::string("a number should follow ") + after, i ? i - 1 : 0);
        Check mine;
        std::swap(mine, check);
        check = [after](const Atom& a) { return a.numeric ? "" : std::string("a number should follow ") + after; };
        Pattern p = element();
        std::swap(mine, check);
        if (p.silent()) fail(std::string("a number should follow ") + after, from);
        return p;
    }

    static Frac positive(const Atom& a) {
        if (a.number > 512) throw TooMuch();
        return Frac::of(std::max(a.number, 0.0));
    }

    Part readStep() {
        Part part{element()};
        Pattern& p = part.pattern;
        for (; i < end && s[i] != ' '; ) {
            char c = s[i];
            size_t from = i;
            if (c == '*' || c == '/') {
                i++;
                Pattern inner = p, by = factor(c == '*' ? "*" : "/");
                p = settings({by}, [inner, c](const std::vector<Atom>& a) { return c == '*' ? fast(positive(a[0]), inner) : slow(positive(a[0]), inner); });
                p.constant = false;
            } else if (c == '!') {
                i++;
                std::string w = i < end && s[i] >= '0' && s[i] <= '9' ? word() : "2";
                part.times = int(Atom(w).number);
                if (part.times < 1 || part.times > 256) fail("! needs a number from 1 to 256", from);
            } else if (c == '@') {
                i++;
                double w = number("@");
                if (w <= 0) fail("@ needs a number above 0", from);
                part.weight = Frac::of(w);
            } else if (c == '?') {
                i++;
                double amount = 0.5;
                if (i < end && wordy(s[i])) amount = number("?");
                p = drop(amount, ++seed, p);
            } else if (c == '(') {
                i++;
                std::vector<Pattern> args;
                for (;;) {
                    args.push_back(factor(args.empty() ? "(" : ","));
                    space();
                    if (at(',')) { i++; continue; }
                    if (at(')')) { i++; break; }
                    fail("this ( is never closed with )", from);
                }
                if (args.size() < 2 || args.size() > 3) fail("a rhythm like this needs two numbers: (3,8)", from);
                Pattern inner = p;
                p = settings(args, [inner](const std::vector<Atom>& a) {
                    return euclid(int(a[0].number), int(a[1].number), a.size() > 2 ? int(a[2].number) : 0, inner);
                });
            } else if (c == ':') {
                i++;
                if (i >= end || s[i] == ' ') fail("a number should follow :", from);
                Pattern which = factor(":");
                bool fixed = p.constant && which.constant;
                Atom joined(p.value.word + ":" + which.value.word);
                p = sample(p, which, [](Event& e, const Event& o) { e.atom = Atom(e.atom.word + ":" + o.atom.word); });
                if (fixed) { p.constant = true; p.value = joined; }
            } else if (dots() || strchr("]>},|", c)) break;
            else fail(std::string("I don't expect ") + c + " here", i);
        }
        return part;
    }

    std::vector<Part> readSteps(const char* close) {
        std::vector<Part> out;
        for (space(); i < end && !strchr(close, s[i]) && s[i] != ',' && s[i] != '|'; space()) {
            size_t from = i;
            if (at('!') && !out.empty()) { i++; out.back().times++; continue; }
            if (at('_') && (i + 1 >= end || !wordy(s[i + 1])) && !out.empty()) { i++; out.back().weight = out.back().weight + 1; continue; }
            if (dots()) {
                i += 2;
                Atom first = out.empty() ? Atom() : out.back().pattern.value, last(number(".."));
                if (out.empty() || !out.back().pattern.constant || !first.numeric) fail(".. goes between two numbers: 0 .. 7", from);
                int a = int(first.number), b = int(last.number), way = b < a ? -1 : 1;
                if (std::abs(b - a) > 256) throw TooMuch();
                for (int v = a; v != b;) {
                    v += way;
                    out.push_back({pure(Atom(std::to_string(v)), {{line, int(from), int(i)}})});
                }
                continue;
            }
            if (strchr("]>})", s[i])) fail(std::string("this ") + s[i] + (*close ? std::string(" should be a ") + close : " closes nothing"), i);
            out.push_back(readStep());
        }
        return out;
    }

    size_t steps = 1;                          // of the last group, for { }

    // Steps up to a closing bracket. "," plays things together, "|" picks one.
    Pattern group(const char* close) {
        std::vector<Pattern> layers;
        bool pick = false, turns = *close == '>', pace = *close == '}';
        size_t first = 0;
        for (;;) {
            std::vector<Step> row;
            for (const Part& p : readSteps(close))
                for (int k = 0; k < p.times; k++) row.push_back({p.pattern, p.weight});
            if (layers.empty()) first = row.size();      // in { } every layer keeps the pace of the first
            layers.push_back(row.empty() ? Pattern() : turns || pace ? alternate(row) : sequence(row));
            if (!at(',') && !at('|')) break;
            pick = pick || at('|');
            i++;
        }
        this->steps = std::max<size_t>(first, 1);
        if (!pick) return stack(layers);
        int own = ++seed;
        return perBar([=](Span t, int64_t bar) { return layers[size_t(chance(Frac(bar), own) * double(layers.size()))](t); });
    }
};

// ---------------------------------------------------------------- Lines

class Compiler {
public:
    // The scale of the piece, for parts that are read from now on.
    static std::string& home() { static thread_local std::string scale; return scale; }

    // Turns the lines of one block into something to play. Throws a Mistake.
    static Program compile(const std::vector<std::string>& code) {
        Compiler c;
        c.code = code;
        size_t first = 0;
        while (first < code.size() && code[first].find_first_not_of(' ') == std::string::npos) first++;
        if (first < code.size() && (code[first] == "synth" || code[first].compare(0, 6, "synth ") == 0)) {
            c.out.patch = std::make_shared<const Patch>(Patch::read(code));
            return c.out;
        }
        if (first < code.size() && code[first].compare(0, 4, "key ") == 0 && partName(code[first]).empty()) return c.key(first);
        if (first < code.size() && code[first].compare(0, 6, "scene ") == 0 && partName(code[first]).empty()) return c.scene(first);
        for (std::string& l : c.code) c.clean(l);
        return c.program();
    }

    // The name of the part that starts on this line, or nothing.
    static std::string partName(const std::string& line) {
        size_t i = 0;
        while (i < line.size() && ((line[i] >= 'a' && line[i] <= 'z') || (line[i] >= 'A' && line[i] <= 'Z') || line[i] == '_' ||
                                   (i && ((line[i] >= '0' && line[i] <= '9') || line[i] == '-')))) i++;
        std::string name = line.substr(0, i);
        if (name == "tempo" || name == "synth" || name == "global" || ((name == "key" || name == "scene") && i + 1 < line.size() && line[i] == ' ' && line[i + 1] != '#') || (i < line.size() && line[i] != ':' && line[i] != ' ')) return "";
        size_t rest = line.find_first_not_of(' ', i);
        return rest == std::string::npos || line[i] == ':' || line[rest] == '#' ? name : "";
    }

    // Where a comment starts: a # with a space before it, as in c#4 it is a note.
    static size_t comment(const std::string& line) {
        for (size_t i = 0; i < line.size(); i++) if (line[i] == '#' && (i == 0 || line[i - 1] == ' ')) return i;
        return line.size();
    }

private:
    std::vector<std::string> code;
    Program out;
    int seed = 0;

    struct Line {
        std::string word;
        int line = 0;
        size_t indent = 0, from = 0, to = 0;   // from and to: the value after the word
        std::vector<Line> under;
    };

    [[noreturn]] static void fail(const std::string& text, int line, size_t at) { throw Mistake{text, line, int(at)}; }

    void clean(std::string& l) const {
        l.resize(comment(l));
        std::replace(l.begin(), l.end(), '\t', ' ');
        l.resize(l.find_last_not_of(' ') + 1);
    }

    // ---- structure

    Line readLine(int n, size_t start) const {
        const std::string& l = code[size_t(n)];
        Line out;
        out.line = n;
        out.indent = l.find_first_not_of(' ', start);
        size_t i = out.indent;
        while (i < l.size() && Reader::wordy(l[i])) i++;
        out.word = l.substr(out.indent, i - out.indent);
        if (out.word.empty()) fail(std::string("a line starts with a word, not ") + l[out.indent], n, out.indent);
        if (!known(out.word)) fail("no setting called " + out.word + didYouMean(out.word), n, out.indent);
        out.from = i;
        out.to = l.size();
        if (!BLOCKS.count(out.word)) return out;
        // "every 4: fast 2" is short for two lines.
        for (size_t colon = i; (colon = l.find(':', colon)) != std::string::npos; colon++) {
            if (colon + 1 < l.size() && l[colon + 1] != ' ') continue;
            out.to = colon;
            if (l.find_first_not_of(' ', colon + 1) != std::string::npos) out.under.push_back(readLine(n, colon + 1));
            break;
        }
        return out;
    }

    std::vector<Line> readLines(size_t& n, size_t indent) const {
        std::vector<Line> out;
        while (n < code.size()) {
            const std::string& l = code[n];
            if (l.empty()) { n++; continue; }
            size_t here = l.find_first_not_of(' ');
            if (here < indent) break;
            if (here > indent) fail("this line should start under the one above it", int(n), here);
            out.push_back(readLine(int(n++), 0));
            size_t next = n;
            while (next < code.size() && code[next].empty()) next++;
            if (next >= code.size()) break;
            size_t deeper = code[next].find_first_not_of(' ');
            if (deeper <= indent) continue;
            const auto details = DETAILS.find(out.back().word);
            if (!BLOCKS.count(out.back().word) && details == DETAILS.end()) fail(out.back().word + " can't have lines under it", int(next), deeper);
            n = next;
            for (Line& under : readLines(n, deeper)) {
                if (details != DETAILS.end() && !details->second.count(under.word))
                    fail(details->first + " can have " + (details->second.size() > 1 ? "attack and release" : "release") + " under it, not " + under.word, under.line, under.indent);
                out.back().under.push_back(under);
            }
        }
        return out;
    }

    // Far down, so that the lines of a key or a scene are never taken for lines of a part.
    static constexpr int DOWN = 1000;
    void moveDown() {
        for (std::string& l : code) clean(l);
        code.insert(code.begin(), size_t(DOWN), "");
    }

    // scene drop, and under it the parts, each with what is different in this scene
    Program scene(size_t first) {
        moveDown();
        auto s = std::make_shared<Scene>();
        size_t n = size_t(DOWN) + first;
        try {
            const std::string head = code[n];
            const size_t from = std::min(head.find_first_not_of(' ', 5), head.size()), to = std::min(head.find_first_of(" :", from), head.size());
            s->name = head.substr(from, to - from);
            if (s->name.empty()) fail("a scene needs a name, like: scene drop", int(n), 0);
            if (!std::all_of(s->name.begin(), s->name.end(), [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; }))
                fail("a scene's name has only letters and digits, like: scene drop", int(n), from);
            seed = 0;
            for (char c : s->name) seed = (seed * 31 + c) % 1000003;
            seed *= 1000;
            const size_t rest = head.find_first_not_of(' ', to);
            if (rest != std::string::npos && head[rest] != ':') fail("a scene has one word for a name, and its parts on the lines below", int(n), rest);
            if (rest != std::string::npos && players(*s, int(n), rest + 1) < head.size()) fail("write this part on a line of its own", int(n), rest + 1);
            size_t indent = 0;
            for (n++; n < code.size();) {
                const std::string l = code[n];
                if (l.empty()) { n++; continue; }
                const size_t here = l.find_first_not_of(' ');
                if (!indent) indent = here;
                if (!here || here != indent) fail("this line should start under the one above it", int(n), here);
                Line own;
                own.word = "scene";
                own.line = int(n);
                const size_t before = s->parts.size(), colon = players(*s, int(n), here);
                if (colon < l.size() && l.find_first_not_of(' ', colon + 1) != std::string::npos) own.under.push_back(readLine(int(n), colon + 1));
                n++;
                while (n < code.size() && code[n].empty()) n++;
                const size_t deeper = n < code.size() ? code[n].find_first_not_of(' ') : 0;
                if (deeper > indent) for (Line& u : readLines(n, deeper)) own.under.push_back(u);
                if (own.under.empty()) continue;
                const Change change = together(own);
                for (size_t i = before; i < s->parts.size(); i++) { s->parts[i].changes = true; s->parts[i].change = change; }
            }
            if (s->parts.empty()) fail("say which parts play, each on a line under it, indented", DOWN + int(first), 0);
        } catch (Mistake& m) { m.line -= m.line >= DOWN ? DOWN : 0; throw; }
        out.scene = s;
        return out;
    }

    // Reads names of parts up to the end of the line or a colon, and says where that is.
    size_t players(Scene& s, int n, size_t at) const {
        const std::string& l = code[size_t(n)];
        for (;;) {
            at = std::min(l.find_first_not_of(' ', at), l.size());
            if (at == l.size() || l[at] == ':') return at;
            const size_t to = std::min(l.find_first_of(" :", at), l.size());
            const std::string name = l.substr(at, to - at);
            if (partName(name) != name) fail(s.parts.empty() ? "a scene has the names of parts under it, not " + name : "to change " + s.parts.back().name + " here, put that on the next line, further in", n, at);
            for (const Scene::Part& p : s.parts) if (p.name == name) fail(name + " is in this scene already", n, at);
            s.parts.push_back({name, n - DOWN, int(at), false, nullptr});
            at = to;
        }
    }

    // key 3 mute bass
    Program key(size_t first) {
        const std::string head = code[first].substr(0, code[first].find(" type ") != std::string::npos ? std::string::npos : comment(code[first]));
        std::istringstream in(head);
        std::string word, number, action, what, more;
        in >> word >> number >> action >> what >> more;
        auto place = [&](const std::string& w) { return w.empty() ? 0 : head.find(w, 4); };
        Atom n(number);
        if (!n.numeric || n.number != std::floor(n.number) || n.number < 2 || n.number > 12) fail("there are keys 2 to 12, like: key 3 mute bass", int(first), 4);
        auto k = std::make_shared<Key>();
        k->number = int(n.number);
        k->action = action;
        k->part = what;
        static const std::set<std::string> PARTS = {"mute", "solo", "run", "scene"}, ALONE = {"play", "stop"};
        if (action == "type") {
            const size_t at = head.find(" type ");
            k->part = at == std::string::npos ? "" : head.substr(at + 6);
            if (k->part.empty()) fail("say what to type, like: key 3 type [~ cp]*2", int(first), 0);
        } else if (action == "tap") {
            if (what != "tempo") fail("tap goes with tempo: key 3 tap tempo", int(first), place(action));
        } else if (PARTS.count(action)) {
            if (what.empty()) fail(action == "scene" ? "say which scene, like: key 3 scene drop" : action + " needs the name of a part, like: key 3 " + action + " bass", int(first), place(action));
        } else if (action != "hold" && !ALONE.count(action))
            fail((action.empty() ? "say what this key does" : "a key can't " + action) + std::string(". It can: mute, solo, run, scene, hold, tap tempo, type, play, stop"), int(first), place(action));
        if (action != "type" && !more.empty()) fail("I don't expect " + more + " here", int(first), place(more));
        moveDown();
        size_t at = size_t(DOWN) + first + 1;
        while (at < code.size() && code[at].empty()) at++;
        try {
            if (action != "hold") {
                if (at < code.size()) fail("only hold takes lines under it", int(at), 0);
            } else {
                if (at >= code.size()) fail("say what happens while it is held on the next line, indented", DOWN + int(first), 0);
                Line l;
                l.word = "hold";
                l.under = readLines(at, code[at].find_first_not_of(' '));
                k->hold = together(l);
            }
        } catch (Mistake& m) { m.line -= m.line >= DOWN ? DOWN : 0; throw; }
        out.key = k;
        return out;
    }

    Program program() {
        size_t n = 0;
        while (n < code.size() && code[n].empty()) n++;
        if (n == code.size()) return out;
        const std::string head = code[n];
        const int first = int(n);
        if (head[0] == ' ') fail("this belongs to a part, but there is no name above it", first, 0);
        if (head.compare(0, 5, "tempo") == 0 && (head.size() == 5 || head[5] == ' ' || head[5] == ':')) {
            size_t from = std::min(head.find_first_not_of(" :", 5), head.size());
            Atom bpm(head.substr(from));
            if (!bpm.numeric || bpm.number < 1 || bpm.number > 999) fail("tempo needs a number from 1 to 999, like: tempo 124", first, from);
            out.tempo = bpm.number;
            for (n++; n < code.size(); n++) if (!code[n].empty()) fail("tempo can't have lines under it", int(n), 0);
            return out;
        }
        if (head.compare(0, 6, "scale ") == 0) {
            Line l;
            l.word = "scale";
            l.line = first;
            l.from = 5;
            l.to = head.size();
            scale(l);
            out.scale = head.substr(std::min(head.find_first_not_of(' ', 5), head.size()));
            for (n++; n < code.size(); n++) if (!code[n].empty()) fail("scale can't have lines under it", int(n), 0);
            return out;
        }
        if (head == "global") {
            n++;
            global(n);
            return out;
        }
        out.part = partName(head);
        if (out.part.empty()) {
            std::string word = head.substr(0, head.find(' '));
            if (known(word)) fail("indent this line, so that it belongs to the part above", first, 0);
            fail("a part starts with its name, like: kick: bd*4", first, 0);
        }
        for (char c : out.part) seed = (seed * 31 + c) % 1000003;
        seed *= 1000;                          // every part has its own luck

        n++;
        std::vector<Line> lines;
        size_t colon = head.find(':');
        if (colon != std::string::npos && head.find_first_not_of(' ', colon + 1) != std::string::npos) {
            Line sound;
            sound.word = "sound";
            sound.line = first;
            sound.from = colon + 1;
            sound.to = head.size();
            lines.push_back(sound);
        }
        size_t next = n;
        while (next < code.size() && code[next].empty()) next++;
        if (next < code.size()) {
            size_t indent = code[next].find_first_not_of(' ');
            for (Line& l : readLines(n, indent)) lines.push_back(l);
            while (n < code.size() && code[n].empty()) n++;
            if (n < code.size()) fail("this line should start under the one above it", int(n), 0);
        }
        if (lines.empty()) fail("this part is empty. Add a line like: sound bd*4", first, 0);
        out.pattern = sources(lines, first);
        auto has = [&](const char* a, const char* b) { return std::any_of(lines.begin(), lines.end(), [&](const Line& l) { return l.word == a || l.word == b; }); };
        if (!home().empty() && has("notes", "note") && !has("scale", "root")) {      // the scale of the piece
            code.push_back("scale " + home());
            Line l;
            l.word = "scale";
            l.line = int(code.size()) - 1;
            l.from = 5;
            l.to = code.back().size();
            out.pattern = scale(l)(out.pattern);
        }
        out.pattern = apply(out.pattern, lines);
        test(first);
        return out;
    }

    // global, and under it what is done to everything together
    void global(size_t n) {
        out.global.present = true;
        size_t indent = 0, last = 0;
        std::string over;                      // the word that this line is under
        for (; n < code.size(); n++) {
            const std::string& l = code[n];
            if (l.empty()) continue;
            Line own;
            own.line = int(n);
            own.indent = l.find_first_not_of(' ');
            own.from = std::min(l.find(' ', own.indent), l.size());
            own.to = l.size();
            own.word = l.substr(own.indent, own.from - own.indent);
            if (!indent) indent = own.indent;
            const bool under = own.indent > indent;
            if (own.indent < indent || (under && (over != "compress" || (last > indent && own.indent != last)))) fail("this line should start under the one above it", int(n), own.indent);
            last = own.indent;
            const bool detail = own.word == "attack" || own.word == "release";
            int which = -1;
            for (int w = 0; w < Global::COUNT; w++) if (own.word == Global::WORDS[w]) which = w;
            if (which < 0) fail("global can have compress, low, mid and high under it, not " + own.word, int(n), own.indent);
            if (detail != under) fail(detail ? own.word + " goes under compress, further in" : own.word + " goes right under global", int(n), own.indent);
            if (!under) over = own.word;
            const Pattern v = value(own, [&](const Atom& a) { return wantNumber(own.word, a); });
            budget = 1000;                     // one bar of a single setting
            const Events events = v({0, 1});
            if (events.empty() || (!v.constant && (events.size() > 1 || events[0].atom.live < 0))) fail(own.word + " needs one number here, or a knob, like: " + own.word + (which >= Global::LOW ? " knob 1 -12 to 12" : " knob 1"), int(n), own.from);
            const Atom a = events[0].atom;
            if (which >= Global::LOW && a.live < 0 && std::fabs(a.number) > 24) fail(own.word + " is in dB, from -24 to 24", int(n), own.from);
            out.global.all[size_t(which)] = {a.number, a.live};
        }
    }

    static bool known(const std::string& w) { return SOURCES.count(w) || CHANGES.count(w) || BLOCKS.count(w) || CONTROLS.count(w); }

    // Plays the first bars in silence, to find problems before they are heard.
    void test(int first) const {
        budget = 100000;
        Events events = out.pattern({0, 16});
        if (events.empty()) return;            // silence can be meant
        bool starts = false, sound = false;
        for (const Event& e : events) {
            starts = starts || e.starts();
            sound = sound || e.controls.count("s");
        }
        if (!sound) fail("this part has no sound yet. Add a line like: sound superpiano", first, 0);
        if (!starts) fail("this needs a rhythm. Add a line like: rhythm x*8", first, 0);
    }

    // ---- values

    static std::string wantNumber(const std::string& word, const Atom& a) {
        return a.numeric ? "" : word + " needs numbers, not " + a.word;
    }

    Pattern value(const Line& l, const Reader::Check& check, size_t from = 0) {
        from = std::max(from, l.from);
        if (code[size_t(l.line)].find_first_not_of(' ', from) >= l.to) fail(l.word + " needs a value after it", l.line, l.indent);
        return Reader(code[size_t(l.line)], l.line, from, l.to, seed, check).all();
    }

    std::vector<Pattern> numbers(const Line& l, size_t least, size_t most) {
        auto check = [&l](const Atom& a) { return wantNumber(l.word, a); };
        std::vector<Pattern> all = Reader(code[size_t(l.line)], l.line, l.from, l.to, seed, check).pieces();
        if (all.size() < least) fail(l.word + " needs a number after it", l.line, l.indent);
        if (all.size() > most) fail(l.word + (most == 0 ? " needs nothing after it" : " has too many numbers. To take turns, write <1 2>"), l.line, l.from + 1);
        return all;
    }

    static std::string checkNote(const Atom& a) {
        double midi;
        return a.numeric || readNote(a.word, midi) ? "" : "I don't know the note " + a.word;
    }
    static std::string checkChord(const Atom& a) {
        std::vector<double> midi;
        return readChord(a.word, midi) ? "" : "I don't know the chord " + a.word;
    }
    static std::string checkScale(const Atom& a) {
        if (SCALES.count(a.word)) return "";
        std::string names;
        for (const char* s : {"major", "minor", "dorian", "blues"}) names += (names.empty() ? "" : ", ") + std::string(s);
        return "I don't know the scale " + a.word + ". Some that I know: " + names;
    }

    static Pattern named(const std::string& name, const Pattern& p) {
        return withEvents(p, [name](Event& e) { put(e, name, e.atom); });
    }

    // "808oh:1" is the sound 808oh and its sample number 1.
    static void put(Event& e, const std::string& name, const Atom& a) {
        size_t colon = name == "s" ? a.word.find(':') : std::string::npos;
        if (colon == std::string::npos) { e.controls[name] = a; return; }
        e.controls["s"] = Atom(a.word.substr(0, colon));
        e.controls["n"] = Atom(a.word.substr(colon + 1));
    }

    Pattern soundValue(const Line& l) {
        return value(l, [this](const Atom& a) {
            out.sounds.insert(a.word);
            return std::string();
        });
    }

    Pattern notes(const Line& l) {
        Pattern p = value(l, checkNote);
        size_t from = code[size_t(l.line)].find_first_not_of(' ', l.from), to = code[size_t(l.line)].find(' ', from);
        if (!MOVEMENTS.count(code[size_t(l.line)].substr(from, to - from))) return p;
        Pattern keys = withEvents(p, [](Event& e) { e.atom = Atom(std::floor(e.atom.number)); });
        keys.moving = p.moving;
        return keys;
    }

    // Sets a control on whatever is playing already.
    static Pattern set(const Pattern& p, const std::string& name, const Pattern& v) {
        return sample(p, v, [name](Event& e, const Event& o) { put(e, name, o.atom); });
    }

    // ---- what a part is made of

    static bool isNote(const std::string& w) { return w == "notes" || w == "note"; }
    static bool isChord(const std::string& w) { return w == "chords" || w == "chord"; }

    // Sounds, notes and chords come together first, whatever their order. One
    // steady value goes along with the rhythm of the others.
    Pattern sources(const std::vector<Line>& lines, int first) {
        std::vector<std::pair<std::string, Pattern>> all;
        Pattern rhythm;
        for (const Line& l : lines) {
            if (l.word == "sound") all.push_back({"s", soundValue(l)});
            else if (isNote(l.word)) all.push_back({"note", notes(l)});
            else if (isChord(l.word)) all.push_back({"chord", value(l, checkChord)});
            else if (l.word == "n") all.push_back({"n", value(l, [](const Atom& a) { return wantNumber("n", a); })});
            else if (l.word == "rhythm") rhythm = value(l, nullptr);
            else if (l.word == "euclid") {
                rhythm = settings(numbers(l, 2, 3), [](const std::vector<Atom>& a) {
                    return euclid(int(a[0].number), int(a[1].number), a.size() > 2 ? int(a[2].number) : 0, pure(Atom(1)));
                });
            }
        }
        if (all.empty()) fail("this part has no sound yet. Add a line like: sound bd*4", first, 0);
        auto rank = [](const Pattern& p) { return p.constant ? 1 : p.moving ? 2 : 0; };
        std::stable_sort(all.begin(), all.end(), [&](auto& a, auto& b) { return rank(a.second) < rank(b.second); });
        Pattern p = named(all[0].first, all[0].second);
        for (size_t i = 1; i < all.size(); i++)
            p = rank(all[i].second) ? set(p, all[i].first, all[i].second) : both(p, named(all[i].first, all[i].second));
        if (rhythm.silent()) return p;
        Pattern hits = filter(rhythm, [](const Event& e) { return !e.atom.off(); });
        return sample(hits, p, [](Event& e, const Event& o) { e.controls = o.controls; });
    }

    Pattern apply(Pattern p, const std::vector<Line>& lines, bool nested = false) {
        for (const Line& l : lines) p = change(l, nested)(p);
        return p;
    }

    Change together(const Line& l) {
        if (l.under.empty()) fail("say what " + l.word + " should do on the next line, indented", l.line, l.indent);
        std::vector<Change> all;
        for (const Line& u : l.under) all.push_back(change(u, true));
        return [all](Pattern p) {
            for (const Change& c : all) p = c(p);
            return p;
        };
    }

    // A change with settings that can be patterns themselves.
    Change with(const Line& l, size_t least, size_t most, const std::function<Pattern(const std::vector<Atom>&, const Pattern&)>& f) {
        std::vector<Pattern> args = numbers(l, least, most);
        return [=](Pattern p) { return settings(args, [=](const std::vector<Atom>& a) { return f(a, p); }); };
    }

    static int whole(const Atom& a) {
        if (a.number > 256) throw TooMuch();
        return std::max(1, int(a.number));
    }
    static Frac frac(const Atom& a) { return Frac::of(a.number); }

    Change scale(const Line& l) {
        const std::string& s = code[size_t(l.line)];
        size_t i = std::min(s.find_first_not_of(' ', l.from), l.to);
        if (i >= l.to) fail("scale needs a value after it, like: scale a1 minor", l.line, l.indent);
        // The first piece is the root if it starts with a note.
        size_t inner = s.find_first_not_of("[<{ ", i), after = inner;
        while (after < l.to && Reader::wordy(s[after])) after++;
        double midi;
        Pattern root, mode;
        size_t end = i;
        if (inner < l.to && readNote(s.substr(inner, after - inner), midi)) {
            int open = 0;
            for (; end < l.to && (open || s[end] != ' '); end++) open += strchr("[<{", s[end]) ? 1 : strchr("]>}", s[end]) ? -1 : 0;
            Line first = l;
            first.to = end;
            root = value(first, checkNote);
        }
        size_t from = s.find_first_not_of(' ', end);
        if (from < l.to) {
            std::string name = s.substr(from, l.to - from);
            if (s[from] == '<' || s[from] == '[') mode = value(l, checkScale, from);
            else {
                name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
                std::string wrong = checkScale(Atom(name));
                if (!wrong.empty()) fail(wrong, l.line, from);
                mode = pure(Atom(name));
            }
        } else mode = pure(Atom("major"));
        return [=](Pattern p) {
            p = set(p, "mode", mode);
            return root.silent() ? p : set(p, "root", root);
        };
    }

    static Pattern sum(const Pattern& p, const std::string& name, const Pattern& v) {
        return sample(p, v, [name](Event& e, const Event& o) { e.controls[name] = Atom(numberOr(e.controls, name.c_str(), 0) + o.atom.number); });
    }

    // "compress .4" and "sidechain .5", with attack and release under them, and
    // "sidechain control", which pushes the others down.
    Change squeeze(const Line& l) {
        std::vector<std::pair<std::string, Pattern>> all;
        const std::string& s = code[size_t(l.line)];
        const size_t from = std::min(s.find_first_not_of(' ', l.from), l.to);
        const bool leads = l.word == "sidechain" && s.substr(from, l.to - from) == "control";
        if (leads) all.push_back({"sidekey", pure(Atom(1))});
        else all.push_back({l.word, value(l, [&](const Atom& a) {
            return a.numeric ? "" : l.word == "sidechain" ? "sidechain needs a number, like .5, or the word control, not " + a.word : wantNumber(l.word, a); })});
        for (const Line& u : l.under) {
            if (l.word == "sidechain" && !leads) fail("release goes under sidechain control. It says how long all the others dip", u.line, u.indent);
            all.push_back({DETAILS.at(l.word).at(u.word), value(u, [&](const Atom& a) { return wantNumber(u.word, a); })});
        }
        return [all](Pattern p) {
            for (auto& a : all) p = set(p, a.first, a.second);
            return p;
        };
    }

    Change control(const Line& l, const Control& c) {
        const std::string& s = code[size_t(l.line)];
        size_t i = s.find_first_not_of(' ', l.from);
        auto check = [&](const Atom& a) { return c.number ? wantNumber(l.word, a) : ""; };
        std::string name = c.name;
        KnobText k;
        if ((name == "cutoff" || name == "hcutoff" || name == "bandf") && findKnob(s.substr(0, l.to), k) && k.wrong.empty() && !k.ranged)
            fail("say how far, like: " + l.word + " knob " + std::to_string(k.knob) + " 200 to 4000", l.line, k.word);
        // "gain * .8" and "speed + 1" change what is there already.
        if (i < l.to && (s[i] == '*' || (s[i] == '+' && i + 1 < l.to && s[i + 1] == ' '))) {
            bool times = s[i] == '*';
            double usual = name == "gain" || name == "speed" ? 1 : 0;
            Pattern v = value(l, check, i + 1);
            return [=](Pattern p) {
                return sample(p, v, [=](Event& e, const Event& o) {
                    double old = numberOr(e.controls, name.c_str(), usual);
                    e.controls[name] = Atom(times ? old * o.atom.number : old + o.atom.number);
                });
            };
        }
        Pattern v = value(l, check);
        return [=](Pattern p) { return set(p, name, v); };
    }

    // What one line does to the pattern above it.
    Change change(const Line& l, bool nested) {
        using Atoms = std::vector<Atom>;
        const std::string& w = l.word;
        if (w == "scale") return scale(l);
        if (DETAILS.count(w)) {
            const size_t at = code[size_t(l.line)].find_first_not_of(' ', l.from);
            if (!l.under.empty() || at >= l.to || !strchr("*+", code[size_t(l.line)][at])) return squeeze(l);
        }
        if (w == "root") { Pattern v = value(l, checkNote); return [=](Pattern p) { return set(p, "root", v); }; }
        if (SOURCES.count(w)) {
            if (!nested) return [](Pattern p) { return p; };      // done by sources() already
            if (w == "sound") { Pattern v = soundValue(l); return [=](Pattern p) { return set(p, "s", v); }; }
            if (isNote(w)) { Pattern v = notes(l); return [=](Pattern p) { return set(p, "note", v); }; }
            if (isChord(w)) { Pattern v = value(l, checkChord); return [=](Pattern p) { return set(p, "chord", v); }; }
            if (w == "n") return control(l, {"n", true});
            Pattern hits = w == "rhythm" ? value(l, nullptr) : settings(numbers(l, 2, 3), [](const Atoms& a) {
                return euclid(int(a[0].number), int(a[1].number), a.size() > 2 ? int(a[2].number) : 0, pure(Atom(1)));
            });
            hits = filter(hits, [](const Event& e) { return !e.atom.off(); });
            return [=](Pattern p) { return sample(hits, p, [](Event& e, const Event& o) { e.controls = o.controls; }); };
        }

        // Who is heard is not up to the pattern, see silenced()
        if (w == "mute" || w == "solo") {
            if (nested) fail(w + " goes right under the name of a part", l.line, l.indent);
            numbers(l, 0, 0);
            return [](Pattern p) { return p; };
        }

        // Pitch
        for (const char* name : {"octave", "transpose", "add"})
            if (w == name) { Pattern v = value(l, [&](const Atom& a) { return wantNumber(w, a); }); return [=](Pattern p) { return sum(p, name, v); }; }

        // Time
        if (w == "fast") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) { return fast(frac(a[0]), p); });
        if (w == "slow") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) { return slow(frac(a[0]), p); });
        if (w == "hurry") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            double by = a[0].number;
            return withEvents(fast(frac(a[0]), p), [by](Event& e) { e.controls["speed"] = Atom(numberOr(e.controls, "speed", 1) * by); });
        });
        if (w == "early") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) { return late(Frac(0) - frac(a[0]), p); });
        if (w == "late") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) { return late(frac(a[0]), p); });
        if (w == "reverse" || w == "rev") { numbers(l, 0, 0); return reverse; }
        if (w == "palindrome") {
            numbers(l, 0, 0);
            return [](Pattern p) { return whenBar(p, reverse(p), [](int64_t bar) { return modulo(bar, 2) == 1; }); };
        }
        if (w == "swing") return with(l, 1, 2, [](const Atoms& a, const Pattern& p) {
            return swing(whole(a[0]), a.size() > 1 ? frac(a[1]) : Frac(1, 6), p);
        });
        if (w == "iter") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            int n = whole(a[0]);
            return perBar([=](Span s, int64_t bar) { return late(Frac(-modulo(bar, n), n), p)(s); });
        });
        if (w == "linger") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            Frac size = frac(a[0]);
            if (size.n <= 0 || size >= Frac(1)) return p;
            return perBar([=](Span s, int64_t bar) {
                Events out;
                while (s.begin < s.end) {
                    Frac shift = size * Frac(((s.begin - Frac(bar)) / size).floor());
                    Span piece{s.begin, std::min(s.end, Frac(bar) + shift + size)};
                    for (Event& e : p({piece.begin - shift, piece.end - shift})) {
                        if (e.whole && e.span.begin < Frac(bar)) continue;
                        e.span = {e.span.begin + shift, e.span.end + shift};
                        e.part = {e.part.begin + shift, e.part.end + shift};
                        out.push_back(std::move(e));
                    }
                    s.begin = piece.end;
                }
                return out;
            });
        });

        // Rhythm
        if (w == "repeat" || w == "ply") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) { return cutUp(whole(a[0]), p, [](Event&, int) {}); });
        if (w == "steps") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            return sample(fast(whole(a[0]), pure(Atom(1))), p, [](Event& e, const Event& o) { e.controls = o.controls; });
        });
        if (w == "drop") {
            int own = ++seed;
            return with(l, 0, 1, [own](const Atoms& a, const Pattern& p) { return drop(a.empty() ? 0.5 : a[0].number, own, p); });
        }
        if (w == "mask") {
            Pattern v = value(l, nullptr);
            return [=](Pattern p) {
                Pattern marked = sample(p, v, [](Event& e, const Event& o) { e.atom = o.atom; });
                return filter(marked, [](const Event& e) { return !e.atom.off(); });
            };
        }
        if (w == "shuffle") {
            int own = ++seed;
            return with(l, 1, 1, [own](const Atoms& a, const Pattern& p) {
                int n = whole(a[0]);
                return reorder(n, p, [=](int64_t bar, int i) {
                    std::vector<int> order;
                    for (int k = 0; k < n; k++) order.push_back(k);
                    for (int k = n - 1; k > 0; k--) std::swap(order[size_t(k)], order[size_t(chance(Frac(bar) + Frac(k, n), own) * (k + 1))]);
                    return order[size_t(i)];
                });
            });
        }
        if (w == "scramble") {
            int own = ++seed;
            return with(l, 1, 1, [own](const Atoms& a, const Pattern& p) {
                int n = whole(a[0]);
                return reorder(n, p, [=](int64_t bar, int i) { return int(chance(Frac(bar) + Frac(i, n), own) * n); });
            });
        }
        if (w == "echo") return with(l, 1, 3, [](const Atoms& a, const Pattern& p) {
            Frac step = a.size() > 1 ? frac(a[1]) : Frac(1, 8);
            double fade = a.size() > 2 ? a[2].number : 0.6;
            std::vector<Pattern> all{p};
            for (int i = 1; i <= std::min(whole(a[0]), 32); i++) {
                double level = std::pow(fade, i);
                all.push_back(withEvents(late(step * Frac(i), p), [level](Event& e) { e.controls["gain"] = Atom(numberOr(e.controls, "gain", 1) * level); }));
            }
            return stack(all);
        });

        // Samples
        if (w == "chop") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            int n = whole(a[0]);
            return cutUp(n, p, [n](Event& e, int i) { narrow(e, i, n); });
        });
        if (w == "striate") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            int n = whole(a[0]);
            std::vector<Step> steps;
            for (int i = 0; i < n; i++) steps.push_back({withEvents(p, [=](Event& e) { narrow(e, i, n); })});
            return sequence(steps);
        });
        if (w == "loopat") return with(l, 1, 1, [](const Atoms& a, const Pattern& p) {
            double bars = std::max(a[0].number, 0.01);
            return withEvents(slow(frac(a[0]), p), [bars](Event& e) {
                e.controls["speed"] = Atom(numberOr(e.controls, "speed", 1) / bars);
                e.controls["unit"] = Atom("c");
            });
        });
        if (w == "slice") {                    // slice 8 0 3 [2 1] 4
            const std::string& s = code[size_t(l.line)];
            size_t from = std::min(s.find_first_not_of(' ', l.from), l.to), end = std::min(s.find(' ', from), l.to);
            Atom n(s.substr(from, end - from));
            if (!n.numeric || n.number < 1 || n.number > 256 || end >= l.to)
                fail("slice needs how many pieces, then which to play: slice 8 0 3 2 1", l.line, l.from);
            int pieces = int(n.number);
            Pattern which = value(l, [](const Atom& a) { return wantNumber("slice", a); }, end);
            return [=](Pattern p) {
                return sample(which, p, [pieces](Event& e, const Event& o) {
                    e.controls = o.controls;
                    narrow(e, int(modulo(int64_t(e.atom.number), pieces)), pieces);
                });
            };
        }

        // Now and then
        if (w == "every") {
            Change f = together(l);
            return with(l, 1, 1, [f](const Atoms& a, const Pattern& p) {
                int n = whole(a[0]);
                return whenBar(p, f(p), [n](int64_t bar) { return modulo(bar, n) == n - 1; });
            });
        }
        if (w == "sometimes" || w == "often" || w == "rarely" || w == "chance") {
            Change f = together(l);
            int own = ++seed;
            double usual = w == "often" ? 0.75 : w == "rarely" ? 0.25 : 0.5;
            return with(l, w == "chance", w == "chance", [=](const Atoms& a, const Pattern& p) {
                double amount = a.empty() ? usual : a[0].number;
                Pattern rest = filter(p, [=](const Event& e) { return chance(e.onset(), own) >= amount; });
                return stack({rest, f(filter(p, [=](const Event& e) { return chance(e.onset(), own) < amount; }))});
            });
        }
        if (w == "bars") {
            Change f = together(l);
            int own = ++seed;
            return with(l, 0, 1, [=](const Atoms& a, const Pattern& p) {
                double amount = a.empty() ? 0.5 : a[0].number;
                return whenBar(p, f(p), [=](int64_t bar) { return chance(Frac(bar), own) < amount; });
            });
        }
        if (w == "when") {
            Change f = together(l);
            Pattern v = value(l, nullptr);
            return [=](Pattern p) {
                Pattern changed = f(p);
                return settings({v}, [=](const Atoms& a) { return a[0].off() ? p : changed; });
            };
        }
        if (w == "off") {
            Change f = together(l);
            return with(l, 1, 1, [f](const Atoms& a, const Pattern& p) { return stack({p, f(late(frac(a[0]), p))}); });
        }
        if (w == "layer") {
            Change f = together(l);
            numbers(l, 0, 0);
            return [f](Pattern p) { return stack({p, f(p)}); };
        }
        if (w == "right") {
            Change f = together(l);
            numbers(l, 0, 0);
            return [f](Pattern p) {
                auto side = [](const Pattern& q, double pan) { return withEvents(q, [pan](Event& e) { e.controls["pan"] = Atom(pan); }); };
                return stack({side(p, 0), side(f(p), 1)});
            };
        }
        if (w == "chunk") {
            Change f = together(l);
            return with(l, 1, 1, [f](const Atoms& a, const Pattern& p) {
                int n = whole(a[0]);
                auto inside = [n](const Event& e) {
                    int64_t bar = e.onset().floor();
                    return (position(e) * Frac(n)).floor() == modulo(bar, n);
                };
                Pattern changed = f(p);
                return stack({filter(p, [=](const Event& e) { return !inside(e); }), filter(changed, inside)});
            });
        }
        if (w == "inside") {
            Change f = together(l);
            return with(l, 1, 1, [f](const Atoms& a, const Pattern& p) { return fast(whole(a[0]), f(slow(whole(a[0]), p))); });
        }

        return control(l, CONTROLS.at(w));
    }
};
