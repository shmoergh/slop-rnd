// The library: beats, melodies and sounds to take into a piece, and the four
// moves that change a pattern. Only text goes in and comes out, without a screen.
//
// A pattern in the library is the code of a part. In a beat, "x" stands for the
// sound of the part that takes it. In a melody, the notes are steps of a scale.

#pragma once

#include "order.hpp"

#include <cmath>
#include <random>

struct Idea {
    enum Kind { BEAT, MELODY, SOUND } kind;
    std::string family, name, code;
};

inline const std::vector<Idea>& ideas() {
    static const std::vector<Idea> all = [] {
        std::vector<Idea> a;
        auto add = [&](Idea::Kind kind, const char* family, std::initializer_list<std::pair<const char*, const char*>> list) {
            for (auto& i : list) a.push_back({kind, family, i.first, i.second});
        };
        add(Idea::BEAT, "kick", {
            {"four", "kick: x*4"},
            {"half", "kick: x ~ ~ ~"},
            {"two step", "kick: x ~ [~ x] ~"},
            {"push", "kick: x x x [x ~ ~ x]"},
            {"break", "kick: [x x] ~ [~ ~ x x] ~"},
            {"gallop", "kick: [x ~ ~ x]*4"},
            {"tumble", "kick: x(3,8) x(3,8,<0 1>)"},
            {"fill", "kick: x*4\n  every 4: fast 2"}});
        add(Idea::BEAT, "clap", {
            {"backbeat", "clap: ~ x ~ x"},
            {"half time", "clap: ~ ~ x ~"},
            {"answer", "clap: ~ x ~ [x ~ ~ x]"},
            {"ghosts", "clap: ~ x ~ [x ~ ~ x?]"},
            {"early", "clap: [~ ~ ~ x] ~ [~ x] ~"},
            {"roll", "clap: ~ x ~ <x x x [x x x x]>"},
            {"flam", "clap: ~ x ~ x\n  off .02\n    gain * .5"}});
        add(Idea::BEAT, "hats", {
            {"offbeat", "hats: [~ x]*4"},
            {"eighths", "hats: x*8"},
            {"sixteenths", "hats: x*16\n  gain * [1 .6 .85 .6]*4"},
            {"shuffle", "hats: x*16\n  swing 8\n  gain * [1 .7 1.1 .8]*4"},
            {"holes", "hats: [x x ~ x]*4"},
            {"skip", "hats: x(7,16)"},
            {"stutter", "hats: x*8\n  sometimes: repeat 2\n  gain * [1 .7]*4"},
            {"breathe", "hats: x*16\n  gain * sine .3 to 1 over 2"}});
        add(Idea::BEAT, "perc", {
            {"three", "perc: x(3,8)"},
            {"five", "perc: x(5,16)"},
            {"corner", "perc: ~ ~ ~ [~ x]"},
            {"talk", "perc: [~ x] ~ [~ ~ x ~] x"},
            {"wander", "perc: x(3,8,<0 2 1 3>)"},
            {"drops", "perc: x*16\n  drop .75\n  pan rand"},
            {"echo", "perc: ~ x ~ ~\n  echo 3 .1875 .6"}});
        add(Idea::BEAT, "whole", {
            {"house", "kick: x*4\nclap: ~ x ~ x\nhats: [~ x]*4"},
            {"techno", "kick: x*4\nhats: x*16\n  gain * [.6 .5 1 .5]*4\nperc: x(3,8,2)"},
            {"garage", "kick: x ~ [~ x] ~\nclap: ~ x ~ x\nhats: x*16\n  swing 8\n  gain * [.6 .4 1 .7]*4"},
            {"boom bap", "kick: [x ~ ~ x] ~ [~ x] ~\nclap: ~ x ~ x\nhats: x*8\n  gain * [1 .7]*4"},
            {"breaks", "kick: [x x] ~ [~ ~ x x] ~\nclap: ~ [x ~ ~ x] ~ [x ~ ~ x?]\nhats: x*8"},
            {"half time", "kick: x ~ ~ [~ ~ x ~]\nclap: ~ ~ x ~\nhats: x*8\n  sometimes: repeat 2"},
            {"electro", "kick: [x ~ ~ x] ~ [~ x] ~\nclap: ~ x ~ x\nhats: x*16\n  gain * [1 .5 .7 .5]*4"}});

        add(Idea::MELODY, "bass", {
            {"offbeat", "bass\n  notes [~ 0]*4"},
            {"pulse", "bass\n  notes 0*8"},
            {"octaves", "bass\n  notes [0 7]*4"},
            {"rolling", "bass\n  notes [~ 0 0 0]*4"},
            {"steps", "bass\n  notes 0 ~ 0 [~ 2] ~ 3 ~ 4"},
            {"deep", "bass\n  notes ~ [~ 0] ~ 0 [~ <2 4>] ~ 0 ~"},
            {"acid", "bass\n  notes 0 0 7 0 3 0 <6 4> 2\n  lpf sine 300 to 2400 over 8\n  sometimes: octave 1"},
            {"dub", "bass\n  notes 0 ~ ~ 0 ~ ~ <3 4> ~\n  echo 2 .1875 .5\n  every 4: add 2"}});
        add(Idea::MELODY, "arps", {
            {"up", "arp\n  notes 0 2 4 7"},
            {"turning", "arp\n  notes 0 2 4 <7 9 6 8>"},
            {"up and down", "arp\n  notes 0 2 4 7 9 7 4 2"},
            {"fives", "arp\n  notes {0 2 4 7 9}%8"},
            {"shadow", "arp\n  notes 0 2 4 <7 9 6 8>\n  off .125\n    octave 1\n    gain * .6"},
            {"surprise", "arp\n  notes 0 2 4 <7 9 6 8>\n  off .125\n    octave 1\n    gain * .6\n  every 4: reverse"},
            {"rain", "arp\n  notes 0 4 7 9 11 9 7 4\n  fast 2\n  drop .3\n  echo 2 .1875 .5"},
            {"clockwork", "arp\n  notes [0 7 4 9]*2\n  iter 4\n  lpf sine 500 to 4000 over 16\n  every 3: octave 1"}});
        add(Idea::MELODY, "chords", {
            {"one", "chords\n  notes [0,2,4]"},
            {"four", "chords\n  notes <[0,2,4] [5,7,9] [3,5,7] [4,6,8]>"},
            {"offbeat", "chords\n  notes <[0,2,4] [5,7,9] [3,5,7] [4,6,8]>\n  rhythm [~ x]*4"},
            {"stabs", "chords\n  notes <[0,2,4,6] [0,2,4,6] [5,7,9,11] [6,8,10]>\n  rhythm x(3,8)"},
            {"push", "chords\n  notes <[0,2,4,6] [3,5,7,9]>\n  rhythm x ~ ~ x ~ ~ x ~"},
            {"open", "chords\n  notes <[0,4,9] [5,9,14] [3,7,12] [4,8,13]>\n  lpf sine 400 to 2500 over 8"},
            {"dub", "chords\n  notes <[0,2,4,6] [3,5,7,9]>\n  rhythm ~ x ~ ~\n  echo 3 .1875 .6\n  lpf drift 500 to 2500 over 2"}});
        add(Idea::MELODY, "leads", {
            {"call", "lead\n  notes 0 ~ 2 4 ~ ~ 3 ~"},
            {"answer", "lead\n  notes <[0 ~ 2 4 ~ ~ 3 ~] [4 ~ 3 2 ~ ~ 0 ~]>"},
            {"long", "lead\n  notes <4 2 [3 1] 0>"},
            {"bells", "lead\n  notes 7 ~ [~ 9] 4 ~ 6 ~ ~\n  echo 2 .125 .5"},
            {"twins", "lead\n  notes <[0 ~ 2 4 ~ ~ 3 ~] [4 ~ 3 2 ~ ~ 0 ~]>\n  layer\n    add 2\n    gain * .6"},
            {"restless", "lead\n  notes 0 [2 4] ~ 3 [~ 7] ~ 4 2\n  sometimes: add 2\n  every 4: fast 2"},
            {"wanderer", "lead\n  notes drift 0 to 9 steps 8\n  drop .4\n  off .25\n    add 4\n    gain * .5"}});

        add(Idea::SOUND, "bass", {
            {"sub", "synth sub\n  sine .8\n  tri .3\n  lpf 300\n  out .9\n    decay .2"},
            {"rubber", "synth rubber\n  pulse .7\n  lpf 300 follow env .5\n    res .3\n  env\n    decay .18\n  out .8"},
            {"acid", "synth acid\n  saw .8\n  lpf 350 follow env .6\n    res .7\n  drive .3\n  env\n    decay .15\n  out .7"},
            {"hauler", "synth hauler\n  saw .8\n  saw .8\n    detune .12\n  lpf 550 follow env .4\n    res .3\n  drive .2\n  env\n    decay .3\n  out .8"}});
        add(Idea::SOUND, "keys", {
            {"pluck", "synth pluck\n  saw .6\n  tri .4\n  lpf 500 follow env .6\n    res .2\n  env\n    decay .12\n  out .7\n    decay .2"},
            {"bell", "synth bell\n  fm .7\n  room .3\n  out .6\n    decay .3"},
            {"organ", "synth organ\n  sine .6\n  tri .3\n  chorus .4\n  out .6"},
            {"stab", "synth stab\n  super .7\n  lpf 900 follow env .5\n  env\n    decay .15\n  room .3\n  out .7"}});
        add(Idea::SOUND, "pads", {
            {"fog", "synth fog\n  super .6\n  lpf 700 follow drift .3\n  room .5\n  drift 2\n  out .6\n    attack .3"},
            {"glass", "synth glass\n  tri .6\n  sine .4\n  chorus .5\n  room .6\n  out .6\n    attack .1"},
            {"engine", "synth engine\n  saw .5\n  noise .15\n  lpf 400 follow lfo .3\n    res .4\n  lfo 2\n  out .6\n    attack .1"}});
        return a;
    }();
    return all;
}

// ---- the lines of a part, with what is under each. One that is switched off is a comment.

struct Group {
    int first = 0, last = 0;
    std::string word, value;                  // no word: a comment of somebody
    bool off = false;
};

inline bool languageWord(const std::string& w) { return SOURCES.count(w) || CHANGES.count(w) || BLOCKS.count(w) || CONTROLS.count(w); }

inline std::vector<Group> groupsOf(const std::vector<Text>& part) {
    std::vector<Group> all;
    size_t base = 0;
    for (int i = 1; i < int(part.size()); i++) {
        const std::string l = plain(part[size_t(i)]);
        size_t at = l.find_first_not_of(' ');
        if (at == std::string::npos) continue;
        if (!base) base = at;
        const bool comment = l[at] == '#';
        size_t deeper = at;
        if (comment) {
            const size_t in = std::min(l.find_first_not_of(' ', at + 1), l.size());
            deeper = at + (in > at + 2 ? in - at - 2 : 0);
            at = in;
        }
        if (!all.empty() && deeper > base && (!comment || all.back().off)) { all.back().last = i; continue; }
        size_t to = at;
        while (to < l.size() && Reader::wordy(l[to])) to++;
        Group g{i, i, l.substr(at, to - at), "", comment};
        if (comment && !languageWord(g.word)) { g.word.clear(); g.off = false; }
        else {
            const std::string rest = l.substr(to, comment ? Compiler::comment(l.substr(to)) : std::max(Compiler::comment(l), to) - to);
            const size_t from = rest.find_first_not_of(' ');
            if (from != std::string::npos) g.value = rest.substr(from, rest.find_last_not_of(' ') + 1 - from);
        }
        all.push_back(g);
    }
    return all;
}

inline size_t indentOf(const std::vector<Text>& part) {
    for (size_t i = 1; i < part.size(); i++) if (!blank(part[i])) return part[i].find_first_not_of(U' ');
    return 2;
}

inline void switchLines(std::vector<Text>& part, const Group& g) {
    const size_t base = indentOf(part);
    for (int i = g.first; i <= g.last; i++) {
        Text& l = part[size_t(i)];
        if (blank(l)) continue;
        if (!g.off) l.insert(std::min(base, l.size()), U"# ");
        else l.erase(l.find(U'#'), l.size() > l.find(U'#') + 1 && l[l.find(U'#') + 1] == U' ' ? 2 : 1);
    }
}

inline bool isMelody(const std::vector<Text>& part) {
    for (const Group& g : groupsOf(part)) if (!g.off && (g.word == "notes" || g.word == "note" || g.word == "chords" || g.word == "chord")) return true;
    return false;
}

// Lines that are the pattern, and not the sound of a part or its settings.
inline bool isPattern(const Group& g) {
    static const std::set<std::string> STAY = {"sound", "scale", "root", "n", "swing", "chop", "striate", "loopat"};
    if (g.word.empty() || STAY.count(g.word)) return false;
    if (SOURCES.count(g.word) || CHANGES.count(g.word) || BLOCKS.count(g.word)) return true;
    const std::string first = g.value.substr(0, g.value.find(' '));       // a setting that a pattern brought along
    return g.value.find("knob") == std::string::npos && (first == "*" || first == "+" || MOVEMENTS.count(first));
}
// The ones that make its notes come first, those that change them last.
inline bool isSource(const Group& g) { return g.word == "notes" || g.word == "note" || g.word == "chords" || g.word == "chord" || g.word == "rhythm" || g.word == "euclid"; }

// ---- the sound of a part

struct SoundPlace { int line = -1; size_t from = 0, to = 0; };

inline SoundPlace soundPlace(const std::vector<Text>& part) {
    const std::vector<SoundText> all = soundTexts(part, 0, int(part.size()) - 1);
    if (all.empty()) return {};
    const std::string l = plain(part[size_t(all[0].line)]);
    size_t from = std::min(l.find_first_not_of(' ', all[0].from), all[0].to), to = all[0].to;
    while (to > from && l[to - 1] == ' ') to--;
    return {all[0].line, from, to};
}
inline std::string soundValue(const std::vector<Text>& part) {
    const SoundPlace p = soundPlace(part);
    return p.line < 0 ? "" : plain(part[size_t(p.line)]).substr(p.from, p.to - p.from);
}
inline std::string mainSound(const std::vector<Text>& part) {
    const std::string v = soundValue(part);
    const std::vector<SoundWord> words = soundWords(v, 0, v.size());
    return words.empty() ? "" : words[0].sound + (words[0].n.empty() ? "" : ":" + words[0].n);
}
inline void writeSound(std::vector<Text>& part, const std::string& value) {
    const SoundPlace p = soundPlace(part);
    if (p.line >= 0) { part[size_t(p.line)].replace(p.from, p.to - p.from, decode(value)); return; }
    const std::string name = Compiler::partName(plain(part[0]));
    part[0] = decode(name + ": " + value);
}

// "x*4" with the sound of the part in place of x.
inline std::string withSound(const std::string& pattern, const std::string& sound) {
    std::string out;
    for (size_t i = 0; i < pattern.size(); i++) {
        const bool alone = pattern[i] == 'x' && (!i || !isalnum(static_cast<unsigned char>(pattern[i - 1]))) && (i + 1 == pattern.size() || !isalnum(static_cast<unsigned char>(pattern[i + 1])));
        out += alone ? sound : std::string(1, pattern[i]);
    }
    return out;
}

// The sounds of its own that a part plays.
inline std::vector<const Shape::Unit*> soundsOf(const Shape& s, const std::string& part) {
    std::vector<const Shape::Unit*> all;
    for (const Shape::Unit& u : s.units) if (u.kind == Shape::SOUND && std::count(u.users.begin(), u.users.end(), part)) all.push_back(&u);
    return all;
}

// ---- which scale, and which chords to follow

// What is known about the piece around a part.
struct Around {
    std::string scale;                        // "a3 minor", what a part without its own gets
    std::string follow;                       // "<0 0 -2 -1>", where its chords go, in steps of that scale
};

// "<am7 am7 fmaj7 g6>" or "<a1 f1>": the first notes, or nothing when it is more than a list.
inline std::vector<double> rootsIn(const std::string& value, bool& minor) {
    std::vector<double> all;
    minor = true;
    const bool turns = !value.empty() && value[0] == '<' && value.back() == '>';
    std::istringstream in(turns ? value.substr(1, value.size() - 2) : value);
    for (std::string w; in >> w;) {
        double key;
        std::vector<double> chord;
        if (readChord(w, chord)) all.push_back(chord[0]);      // "c" alone is a chord as well
        else if (readNote(w, key)) all.push_back(key);
        else return {};
        if (all.size() == 1 && chord.size() > 1) minor = std::fmod(chord[1] - chord[0], 12) == 3;
    }
    if (!turns && all.size() > 1) return {};
    return all;
}

inline std::string noteName(double key) {
    static const char* const NAMES[] = {"c", "c#", "d", "eb", "e", "f", "f#", "g", "ab", "a", "bb", "b"};
    const int k = int(key);
    return NAMES[((k % 12) + 12) % 12] + std::to_string(int(std::floor(k / 12.0)) - 1);
}

inline std::string stepsOf(const std::vector<double>& roots, double root, bool minor) {
    const std::vector<int>& scale = SCALES.at(minor ? "minor" : "major");
    std::string s;
    bool moves = false;
    for (double r : roots) {
        const int by = ((int(r - root) % 12) + 12) % 12;
        const auto at = std::find(scale.begin(), scale.end(), by);
        if (at == scale.end()) return "";
        int step = int(at - scale.begin());
        if (step > 3) step -= 7;               // the closest way
        moves = moves || step;
        s += (s.empty() ? "" : " ") + std::to_string(step);
    }
    return moves ? "<" + s + ">" : "";
}

// "own" is the part it is for. "home" is the scale of the piece, if it has one.
inline Around aroundOf(const std::vector<std::vector<Text>>& parts, const std::string& own, const std::string& home) {
    Around a;
    std::string rootValue, chordValue, scale;
    for (const auto& part : parts) {
        const bool mine = Compiler::partName(plain(part[0])) == own;
        for (const Group& g : groupsOf(part)) {
            if (g.off) continue;
            if (g.word == "root" && (mine || rootValue.empty())) rootValue = g.value;
            if ((g.word == "chords" || g.word == "chord") && !mine && chordValue.empty()) chordValue = g.value;
            if (g.word == "scale" && !mine && scale.empty()) scale = g.value;
        }
    }
    bool minor = true, unused = true;
    std::vector<double> roots = rootsIn(rootValue, unused), chords = rootsIn(chordValue, minor);
    const std::vector<double>& moves = chords.empty() ? roots : chords;
    a.scale = !home.empty() ? home : !scale.empty() ? scale : (moves.empty() ? "a3" : noteName(moves[0])) + (minor ? " minor" : " major");
    double root = 57;
    readNote(a.scale.substr(0, a.scale.find(' ')), root);
    if (!moves.empty()) a.follow = stepsOf(moves, root, a.scale.find("major") == std::string::npos);
    return a;
}

// ---- taking one

// A melody goes into a part: it keeps its sound and settings.
inline std::vector<Text> withMelody(const std::vector<Text>& part, const Idea& idea, const Around& around, bool home) {
    std::vector<Text> code;
    for (size_t at = 0; at < idea.code.size(); at = std::min(idea.code.find('\n', at), idea.code.size() - 1) + 1)
        code.push_back(decode(idea.code.substr(at, idea.code.find('\n', at) - at)));
    const size_t indent = indentOf(part);
    std::vector<Text> out = {part[0]}, late;
    auto put = [&](std::vector<Text>& to, const std::vector<Text>& from, const Group& g, size_t was) {
        for (int i = g.first; i <= g.last; i++) if (!blank(from[size_t(i)])) to.push_back(Text(indent, U' ') + from[size_t(i)].substr(std::min(was, from[size_t(i)].size())));
    };
    bool swing = false, scale = false, octave = false;
    for (const Group& g : groupsOf(code)) {
        swing = swing || g.word == "swing";
        octave = octave || g.word == "octave";
        put(isSource(g) && !g.off ? out : late, code, g, indentOf(code));
    }
    for (const Group& g : groupsOf(part)) {
        if (isPattern(g) || g.word == "root" || g.word == "n" || (g.word == "swing" && swing)) continue;
        if (g.word == "scale") { if (g.off) continue; scale = true; }
        put(out, part, g, indentOf(part));
    }
    const std::string sound = mainSound(part);
    if (!sound.empty() && soundValue(part) != sound) writeSound(out, sound);
    const bool bass = idea.family == "bass";
    auto line = [&](const std::string& s) { out.push_back(Text(indent, U' ') + decode(s)); };
    if (!scale && !home) {                    // each family has its place: a bass is two octaves down
        const size_t space = around.scale.find(' ');
        double key = 57;
        readNote(around.scale.substr(0, space), key);
        key = std::fmod(key, 12) + (bass ? 24 : 48);
        line("scale " + noteName(key) + (space == std::string::npos ? "" : around.scale.substr(space)));
    } else if (!scale && bass && !octave) line("octave -2");
    if (bass && !around.follow.empty()) line("add " + around.follow);
    out.insert(out.end(), late.begin(), late.end());
    return out;
}

inline std::vector<Text> withBeat(const std::vector<Text>& part, const std::vector<Text>& code) {
    const size_t indent = indentOf(part);
    std::vector<Text> out = {part[0]}, late;
    bool swing = false;
    for (const Group& g : groupsOf(code)) {
        swing = swing || g.word == "swing";
        for (int i = g.first; i <= g.last; i++) late.push_back(Text(indent, U' ') + code[size_t(i)].substr(std::min(indentOf(code), code[size_t(i)].size())));
    }
    for (const Group& g : groupsOf(part)) {
        if (isPattern(g) || (g.word == "swing" && swing)) continue;
        for (int i = g.first; i <= g.last; i++) if (!blank(part[size_t(i)])) out.push_back(part[size_t(i)]);
    }
    const std::string sound = mainSound(part);
    writeSound(out, withSound(soundValue(code), sound.empty() ? "bd" : sound));
    out.insert(out.end(), late.begin(), late.end());
    return out;
}

// The parts of a beat, each with its code.
inline std::vector<std::vector<Text>> partsOf(const std::string& code) {
    std::vector<std::vector<Text>> all;
    std::istringstream in(code);
    for (std::string l; std::getline(in, l);) {
        if (all.empty() || (!l.empty() && l[0] != ' ')) all.push_back({});
        all.back().push_back(decode(l));
    }
    return all;
}

// A new part for it, with a sound that suits it.
inline std::vector<Text> freshPart(const std::string& name, const std::string& family) {
    static const std::map<std::string, std::string> ALL = {
        {"kick", "kick: 909\n  gain 1.1"}, {"clap", "clap: cp\n  room .2"}, {"hats", "hats: hh\n  gain .8"}, {"perc", "perc: 808mt\n  gain .9"},
        {"bass", "bass\n  sound supersquare\n  lpf 700\n  gain .9\n  length .14"}, {"arps", "arp\n  sound supersquare\n  lpf 1800\n  gain .7\n  length .12\n  room .3"},
        {"chords", "chords\n  sound supersaw\n  lpf 1800\n  gain .7\n  room .3"}, {"leads", "lead\n  sound supersaw\n  lpf 2500\n  gain .7\n  length .2\n  room .3"}};
    auto it = ALL.find(family);
    std::vector<Text> code = partsOf(it == ALL.end() ? "kick: 909" : it->second)[0];
    const std::string head = plain(code[0]);
    code[0] = decode(name + (head.find(':') == std::string::npos ? "" : head.substr(head.find(':'))));
    return code;
}

// What to keep of a part: its pattern without its sound.
inline std::string patternOf(const std::vector<Text>& part) {
    const bool melody = isMelody(part);
    const std::string name = Compiler::partName(plain(part[0]));
    std::string head = name;
    if (!melody) {
        const std::string value = soundValue(part), sound = mainSound(part);
        const std::vector<SoundWord> words = soundWords(value, 0, value.size());
        std::string with = value;
        for (size_t i = words.size(); i-- > 0;) if (words[i].sound + (words[i].n.empty() ? "" : ":" + words[i].n) == sound) with.replace(words[i].from, words[i].to - words[i].from, "x");
        head += ": " + with;
    }
    std::string out = head + "\n";
    for (const Group& g : groupsOf(part)) {
        if (!isPattern(g) && g.word != "swing") continue;
        for (int i = g.first; i <= g.last; i++) if (!blank(part[size_t(i)])) out += encode(part[size_t(i)]) + "\n";
    }
    return out;
}

// ---- a beat as a row of 16 steps

using Steps16 = std::vector<std::string>;     // the sound of each, or nothing

// False when the steps can't show all of it.
inline bool readSteps16(const std::vector<Text>& part, Steps16& steps) {
    steps.assign(16, "");
    const std::string value = soundValue(part);
    if (value.empty() || value.find_first_of("<?|%{") != std::string::npos) return false;
    for (const Group& g : groupsOf(part)) if (!g.off && (isSource(g) || g.word == "n" || g.word == "slice")) return false;
    try {
        budget = 20000;
        for (int bar = 0; bar < 2; bar++) {
            Steps16 now(16);
            for (const Event& e : Compiler::compile({"x: " + value}).pattern({bar, bar + 1})) {
                const Frac at = (e.span.begin - Frac(bar)) * Frac(16);
                if (!e.starts() || Frac(at.floor()) < at || !e.controls.count("s")) return false;
                std::string& s = now[size_t(at.floor())];
                if (!s.empty()) return false;
                s = e.controls.at("s").word + (e.controls.count("n") ? ":" + e.controls.at("n").word : "");
            }
            if (bar && now != steps) return false;
            steps = now;
        }
    } catch (...) { return false; }
    return true;
}

inline std::string writeSteps16(const Steps16& steps) {
    auto shorter = [](std::vector<std::string> a, size_t least) {
        while (a.size() > least) {
            bool half = true;
            for (size_t i = 1; i < a.size(); i += 2) half = half && a[i] == "~";
            if (!half) break;
            for (size_t i = 0; i < a.size() / 2; i++) a[i] = a[2 * i];
            a.resize(a.size() / 2);
        }
        return a;
    };
    // "[a b]", or "a*4" when all are the same
    auto join = [](const std::vector<std::string>& a, bool brackets) {
        for (size_t n = 1; n < (brackets ? a.size() : 2); n *= 2) {
            bool same = true;
            for (size_t i = n; i < a.size(); i++) same = same && a[i] == a[i - n];
            if (!same) continue;
            if (n == 1 && (a[0] == "~" || a[0].find('*') != std::string::npos)) { if (a[0] == "~") return a[0]; break; }
            std::string s;
            for (size_t i = 0; i < n; i++) s += (i ? " " : "") + a[i];
            return (n > 1 ? "[" + s + "]" : s) + "*" + std::to_string(a.size() / n);
        }
        std::string s;
        for (size_t i = 0; i < a.size(); i++) s += (i ? " " : "") + a[i];
        return brackets && a.size() > 1 ? "[" + s + "]" : s;
    };
    std::vector<std::string> all;
    for (const std::string& s : steps) all.push_back(s.empty() ? "~" : s);
    bool same = true;
    for (const std::string& s : all) same = same && s == all[0];
    if (same) return all[0] == "~" ? "~" : all[0] + "*16";
    const std::vector<std::string> few = shorter(all, 4);
    if (few.size() <= 4) return join(few, false);
    std::vector<std::string> beats;
    for (size_t b = 0; b < 4; b++) beats.push_back(join(shorter({all.begin() + long(4 * b), all.begin() + long(4 * b + 4)}, 1), true));
    if (beats[0] == beats[1] && beats[1] == beats[2] && beats[2] == beats[3]) {
        const size_t star = beats[0].rfind('*');               // "x*2" four times is "x*8"
        if (star != std::string::npos && beats[0].find(' ') == std::string::npos) return beats[0].substr(0, star + 1) + std::to_string(4 * atoi(beats[0].c_str() + star + 1));
        return beats[0] + "*4";
    }
    if (beats[0] == beats[2] && beats[1] == beats[3]) return "[" + beats[0] + " " + beats[1] + "]*2";
    std::string s;
    for (const std::string& b : beats) s += (s.empty() ? "" : " ") + b;
    return s;
}

// ---- the four moves

enum Move { FULLER, THINNER, ANOTHER, STRANGER };

struct Moved { std::vector<Text> part; std::string says; };    // nothing in the part: it did not work, and why

namespace moves {
using Chance = std::mt19937;
inline int below(Chance& c, size_t n) { return int(c() % std::max<size_t>(n, 1)); }

// Adds one of these that isn't there yet.
inline Moved addLine(std::vector<Text> part, const std::vector<std::string>& all, Chance& c, const std::string& none) {
    const std::vector<Group> groups = groupsOf(part);
    std::vector<std::string> left;
    for (const std::string& a : all) {
        const std::vector<Text> code = partsOf("p\n  " + a)[0];
        const Group g = groupsOf(code)[0];
        if (std::none_of(groups.begin(), groups.end(), [&](const Group& h) { return h.word == g.word && isPattern(h); })) left.push_back(a);
    }
    if (left.empty()) return {{}, none};
    const std::string a = left[size_t(below(c, left.size()))];
    const size_t indent = indentOf(part);
    std::istringstream in(a);
    for (std::string l; std::getline(in, l);) part.push_back(Text(indent, U' ') + decode(l));
    return {part, "added " + a.substr(0, a.find('\n'))};
}

inline Moved switchOff(std::vector<Text> part) {
    const std::vector<Group> groups = groupsOf(part);
    for (size_t i = groups.size(); i-- > 0;) {
        if (groups[i].off || !isPattern(groups[i]) || isSource(groups[i]) || groups[i].word == "add" || groups[i].word == "octave") continue;
        switchLines(part, groups[i]);
        return {part, groups[i].word + " is off"};
    }
    return {{}, ""};
}

// The numbers of a line of notes that are notes, and not in "*4", "(3,8)" or "%8".
struct Number { size_t from, to; int value; };
inline std::vector<Number> notesIn(const std::string& value) {
    std::vector<Number> all;
    for (size_t i = 0; i < value.size();) {
        const char before = i ? value[i - 1] : ' ';
        const bool digit = isdigit(static_cast<unsigned char>(value[i])), minus = value[i] == '-' && i + 1 < value.size() && isdigit(static_cast<unsigned char>(value[i + 1]));
        if (!(digit || minus) || strchr("*/!@?%:.", before) || isalnum(static_cast<unsigned char>(before))) {
            if (value[i] == '(') { i = std::min(value.find(')', i), value.size()); continue; }
            i++;
            if (digit) while (i < value.size() && (isdigit(static_cast<unsigned char>(value[i])) || value[i] == '.')) i++;
            continue;
        }
        size_t to = i + 1;
        while (to < value.size() && isdigit(static_cast<unsigned char>(value[to]))) to++;
        all.push_back({i, to, atoi(value.substr(i, to - i).c_str())});
        i = to;
    }
    return all;
}

inline void writeValue(std::vector<Text>& part, const Group& g, const std::string& value) {
    Text& l = part[size_t(g.first)];
    const size_t at = plain(l).find(g.value, plain(l).find(g.word) + g.word.size());
    l.replace(at, g.value.size(), decode(value));
}

inline const Group* notesLine(const std::vector<Group>& groups) {
    for (const Group& g : groups) if (!g.off && (g.word == "notes" || g.word == "note") && !MOVEMENTS.count(g.value.substr(0, g.value.find(' ')))) return &g;
    return nullptr;
}
inline const Group* chordsLine(const std::vector<Group>& groups) {
    for (const Group& g : groups) if (!g.off && (g.word == "chords" || g.word == "chord")) return &g;
    return nullptr;
}

// The same rhythm with other notes. The one it starts from stays.
inline Moved otherNotes(std::vector<Text> part, Chance& c) {
    const std::vector<Group> groups = groupsOf(part);
    const Group* g = notesLine(groups);
    if (!g && (g = chordsLine(groups))) {     // the same chords in another order, or other notes by name
        std::vector<std::string> words;
        std::vector<std::pair<size_t, size_t>> at;
        for (size_t i = 0; i < g->value.size();) {
            size_t to = i;
            while (to < g->value.size() && Reader::wordy(g->value[to])) to++;
            if (to > i && isalpha(static_cast<unsigned char>(g->value[i]))) { at.push_back({i, to}); words.push_back(g->value.substr(i, to - i)); }
            i = std::max(to, i + 1);
        }
        const std::vector<std::string> was = words;
        for (int k = 0; k < 20 && words == was; k++) std::shuffle(words.begin() + (words.empty() ? 0 : 1), words.end(), c);
        if (words == was) return {{}, "these chords have no other order"};
        std::string value = g->value;
        for (size_t i = at.size(); i-- > 0;) value.replace(at[i].first, at[i].second - at[i].first, words[i]);
        writeValue(part, *g, value);
        return {part, "the chords in another order"};
    }
    if (!g) return {{}, "there are no notes to change here"};
    const std::vector<Number> all = notesIn(g->value);
    if (all.empty()) return {{}, "write the notes as steps of a scale, such as 0 2 4"};
    if (g->value.find(',') != std::string::npos) {                       // chords of steps: each moves as a whole
        std::string value = g->value;
        size_t end = all.size();
        for (size_t i = all.size(); i-- > 0;) {
            if (i && value.find_last_of("[<", all[i].from) == value.find_last_of("[<", all[i - 1].from)) continue;
            const int by = i ? std::vector<int>{-2, -1, 1, 2, 3}[size_t(below(c, 5))] : 0;
            for (size_t k = end; k-- > i;) value.replace(all[k].from, all[k].to - all[k].from, std::to_string(all[k].value + by));
            end = i;
        }
        if (value == g->value) return {{}, "there is only one chord. Try fuller"};
        writeValue(part, *g, value);
        return {part, "other chords"};
    }
    std::map<int, int> to;
    std::set<int> used = {all[0].value};
    to[all[0].value] = all[0].value;
    for (const Number& n : all) {
        if (to.count(n.value)) continue;
        int is = n.value;
        for (int k = 0; k < 20 && (is == n.value || used.count(is)); k++) is = n.value + below(c, 7) - 3;
        used.insert(to[n.value] = is);
    }
    std::string value = g->value;
    if (to.size() == 1) {                      // a single note: the later ones move
        std::string row;
        if (all.size() > 1) for (size_t i = all.size(); i-- > 1;) { if (below(c, 2)) value.replace(all[i].from, all[i].to - all[i].from, std::to_string(all[i].value + std::vector<int>{2, 4, 7, -1, 3}[size_t(below(c, 5))])); }
        else value.replace(all[0].from, all[0].to - all[0].from, "<" + std::to_string(all[0].value) + " " + std::to_string(all[0].value + 1 + below(c, 4)) + ">");
    } else for (size_t i = all.size(); i-- > 0;) value.replace(all[i].from, all[i].to - all[i].from, std::to_string(to[all[i].value]));
    if (value == g->value) value.replace(all.back().from, all.back().to - all.back().from, std::to_string(all.back().value + 2));
    writeValue(part, *g, value);
    return {part, "other notes"};
}

inline Moved fewerNotes(std::vector<Text> part, Chance& c) {
    const std::vector<Group> groups = groupsOf(part);
    const Group* g = notesLine(groups);
    const std::vector<Number> all = g ? notesIn(g->value) : std::vector<Number>();
    if (all.size() < 3 || g->value.find(',') != std::string::npos) return {{}, "that is as thin as it gets"};
    const Number n = all[size_t(1 + below(c, all.size() - 1))];
    std::string value = g->value;
    value.replace(n.from, n.to - n.from, "~");
    writeValue(part, *g, value);
    return {part, "a note less"};
}

inline int weight(int step) { return step % 16 == 0 ? 4 : step % 8 == 0 ? 3 : step % 4 == 0 ? 2 : step % 2 == 0 ? 1 : 0; }
}

inline Moved movedOnce(const std::vector<Text>& was, Move move, unsigned seed) {
    using namespace moves;
    Chance c(seed);
    std::vector<Text> part = was;
    const bool melody = isMelody(part);
    const std::vector<Group> groups = groupsOf(part);
    static const std::vector<std::string> ODD = {"every 4: reverse", "sometimes: octave 1", "rarely: repeat 3", "iter 4", "chunk 4: reverse", "bars .3: fast 2"};

    if (move == FULLER)
        for (const Group& g : groups) if (g.off && isPattern(g)) { switchLines(part, g); return {part, g.word + " is on"}; }
    if (melody) {
        if (move == FULLER) return addLine(part, {"off .125\n  octave 1\n  gain * .6", "layer\n  add 2\n  gain * .6", "echo 2 .1875 .5", "often: repeat 2", "lpf sine 400 to 3000 over 8"}, c, "it has every line I know. Try stranger");
        if (move == ANOTHER) return otherNotes(part, c);
        if (move == STRANGER) {
            std::vector<std::string> odd = ODD;
            odd.insert(odd.end(), {"off .1875\n  add 4\n  gain * .5", "lpf drift 300 to 4000 over 1", "every 3: add 2"});
            return addLine(part, odd, c, "stranger than this it won't get");
        }
        const Moved less = switchOff(part);
        return less.part.empty() ? fewerNotes(part, c) : less;
    }
    Steps16 steps;
    const bool row = readSteps16(part, steps);
    const std::string sound = mainSound(part);
    if (sound.empty()) return {{}, "this part has no sound yet"};
    std::vector<int> on, empty;
    for (int i = 0; i < 16; i++) (steps[size_t(i)].empty() ? empty : on).push_back(i);
    auto write = [&](const std::string& says) { writeSound(part, writeSteps16(steps)); return Moved{part, says}; };
    if (move == FULLER) {
        if (row && !empty.empty()) {          // on the strongest places that are free, with some luck
            std::stable_sort(empty.begin(), empty.end(), [](int a, int b) { return weight(a) > weight(b); });
            const auto best = std::count_if(empty.begin(), empty.end(), [&](int i) { return weight(i) == weight(empty[0]); });
            steps[size_t(empty[size_t(below(c, size_t(best)))])] = sound;
            return write("a hit more");
        }
        return addLine(part, {"every 4: fast 2", "sometimes: repeat 2", "echo 1 .1875 .5"}, c, "it is full");
    }
    if (move == THINNER) {
        const Moved less = switchOff(part);
        if (!less.part.empty()) return less;
        if (row && on.size() > 1) {
            std::stable_sort(on.begin(), on.end(), [](int a, int b) { return weight(a) < weight(b); });
            const auto least = std::count_if(on.begin(), on.end(), [&](int i) { return weight(i) == weight(on[0]); });
            steps[size_t(on[size_t(below(c, size_t(least)))])].clear();
            return write("a hit less");
        }
        if (row) return {{}, "that is as thin as it gets"};
        return addLine(part, {"drop .25"}, c, "that is as thin as it gets");
    }
    if (move == STRANGER) {
        if (row) {                             // a hit moves between the beats, or a new one comes there
            std::vector<int> odd;
            for (int i : empty) if (i % 4) odd.push_back(i);
            if (!odd.empty() && below(c, 3)) {
                const int to = odd[size_t(below(c, odd.size()))];
                std::vector<int> free;
                for (int i : on) if (i) free.push_back(i);
                if (free.size() > 1 && below(c, 2)) steps[size_t(free[size_t(below(c, free.size()))])].clear();
                steps[size_t(to)] = sound;
                return write("a hit where you don't expect it");
            }
        }
        std::vector<std::string> odd;          // reversed or shifted in pitch says nothing on a row of the same hits
        for (const std::string& o : ODD) if (o.find("octave") == std::string::npos) odd.push_back(o);
        return addLine(part, odd, c, "stranger than this it won't get");
    }
    // Another one of the same kind
    const std::string name = Compiler::partName(plain(part[0]));
    std::vector<const Idea*> same, any;
    for (const Idea& i : ideas()) if (i.kind == Idea::BEAT && i.family != "whole") { any.push_back(&i); if (name.compare(0, i.family.size(), i.family) == 0) same.push_back(&i); }
    if (same.empty()) for (const Idea* i : any) if (i->family == "perc") same.push_back(i);
    for (int k = 0; k < 30; k++) {
        const Idea& i = *same[size_t(below(c, same.size()))];
        const std::vector<Text> next = withBeat(part, partsOf(i.code)[0]);
        if (next != part) return {next, i.name};
    }
    return {{}, "there is no other one"};
}

// "seed" makes it another one each time. What comes out can always be played.
inline Moved moved(const std::vector<Text>& was, Move move, unsigned seed) {
    for (unsigned k = 0; k < 4; k++) {
        const Moved m = movedOnce(was, move, seed + 7919 * k);
        if (m.part.empty()) return m;
        std::vector<std::string> code;
        for (const Text& l : m.part) code.push_back(plain(l));
        try {
            Compiler::compile(code);
            budget = 1500;                     // the player has 5000 for a moment like this
            Compiler::compile(code).pattern({0, Frac(1, 8)});
            return m;
        } catch (const TooMuch&) {
        } catch (const Mistake& e) { return {{}, "there is a mistake in it: " + e.text}; }
    }
    return {{}, "with that it would be too much to play"};
}

// ---- a picture of one

struct Dot { double start, length, key; };    // in bars, and 0 to 1 from low to high

inline std::vector<Dot> dotsOf(const std::vector<Text>& part, int bars) {
    std::vector<Dot> all;
    try {
        budget = 50000;
        std::vector<std::string> code;
        for (const Text& l : part) code.push_back(plain(l));
        for (const Event& e : Compiler::compile(code).pattern({0, bars})) {
            if (!e.starts()) continue;
            std::vector<double> keys;
            if (!pitches(e.controls, keys)) keys = {60};
            for (double k : keys) all.push_back({e.span.begin.value(), (e.span.end - e.span.begin).value(), k});
        }
    } catch (...) { return {}; }
    double low = 1e9, high = -1e9;
    for (const Dot& d : all) { low = std::min(low, d.key); high = std::max(high, d.key); }
    for (Dot& d : all) d.key = high > low ? (d.key - low) / (high - low) : .5;
    return all;
}
