// How a piece is put together: which sound belongs to which part, and who plays
// in a scene. It only looks at the text and changes it, without a screen.

#pragma once

#include "language.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

// ---- the sounds that a part names

struct SoundText { int line; size_t from, to; };                        // where some are written
struct SoundWord { size_t from, to; std::string sound, n; };            // one of them, and its sample number

inline std::vector<SoundWord> soundWords(const std::string& l, size_t from, size_t to) {
    std::vector<SoundWord> all;
    for (size_t i = from; i < to;) {
        if (!isalnum(static_cast<unsigned char>(l[i]))) { i++; continue; }
        SoundWord w{i, i, "", ""};
        while (w.to < to && (isalnum(static_cast<unsigned char>(l[w.to])) || l[w.to] == '_')) w.to++;
        w.sound = l.substr(i, w.to - i);
        const bool number = w.sound.find_first_not_of("0123456789") == std::string::npos;
        if (w.to + 1 < to && l[w.to] == ':' && isdigit(static_cast<unsigned char>(l[w.to + 1]))) {
            size_t end = w.to + 1;
            while (end < to && isdigit(static_cast<unsigned char>(l[end]))) end++;
            w.n = l.substr(w.to + 1, end - w.to - 1);
            w.to = end;
        }
        if (!(number && i > from && strchr("*/!@?(%,.", l[i - 1]))) all.push_back(w);
        i = w.to;
    }
    return all;
}

// In the lines of a part, from the one with its name.
inline std::vector<SoundText> soundTexts(const std::vector<Text>& lines, int first, int last) {
    std::vector<SoundText> all;
    for (int i = first; i <= last; i++) {
        const std::string l = plain(lines[size_t(i)]);
        const size_t end = Compiler::comment(l), from = l.find_first_not_of(' ');
        if (from == std::string::npos || from >= end) continue;
        const size_t colon = l.find(':');
        if (i == first) { if (colon < end) all.push_back({i, colon + 1, end}); continue; }
        if (l.compare(from, 6, "sound ") == 0) all.push_back({i, from + 6, end});
        const size_t inner = l.find(": sound ");
        if (inner < end) all.push_back({i, inner + 8, end});
    }
    return all;
}

// ---- how loud a part is

// What its fader moves: "gain .8", or "gain * .8" under a gain that is a pattern.
struct Loudness {
    enum Kind { NONE, NUMBER, KNOB, PATTERN } kind = NONE;
    bool factor = false;
    int line = -1;
    size_t from = 0, to = 0;                   // of the number
    double value = 1;
};

inline Loudness loudnessOf(const std::vector<Text>& part) {
    Loudness is;
    size_t indent = 0;
    for (size_t i = 1; i < part.size(); i++) {
        std::string l = plain(part[i]);
        l.resize(Compiler::comment(l));
        const size_t at = l.find_first_not_of(' ');
        if (at == std::string::npos) continue;
        if (!indent) indent = at;
        const size_t gap = std::min(l.find(' ', at), l.size());
        const std::string word = l.substr(at, gap - at);
        if (at != indent || (word != "gain" && word != "volume" && word != "vol")) continue;
        size_t from = l.find_first_not_of(' ', gap), to = l.find_last_not_of(' ') + 1;
        if (from == std::string::npos || l[from] == '+' || l[from] == '-') continue;
        const bool factor = l[from] == '*';
        if (factor && (from = l.find_first_not_of(' ', from + 1)) == std::string::npos) continue;
        const Atom a(l.substr(from, to - from));
        KnobText t;
        const Loudness::Kind kind = a.numeric ? Loudness::NUMBER : findKnob(l, t) && t.wrong.empty() ? Loudness::KNOB : Loudness::PATTERN;
        if (factor && kind == Loudness::PATTERN) { is = {kind, false, int(i), from, to, 1}; continue; }
        is = {kind, factor, int(i), from, to, a.numeric ? a.number : 1};     // a later one counts, whatever was before it
    }
    return is;
}

// The part with its fader somewhere else. "added" is where a line came in, or -1.
inline std::vector<Text> withLoudness(std::vector<Text> part, double value, int& added) {
    const Loudness is = loudnessOf(part);
    const Text number = decode(writeNumber(value));
    added = -1;
    if (is.kind == Loudness::NUMBER) part[size_t(is.line)].replace(is.from, is.to - is.from, number);
    else if (is.kind != Loudness::KNOB) {
        size_t indent = 2, last = 0;
        for (size_t i = part.size(); i-- > 1;) if (!blank(part[i])) { indent = part[i].find_first_not_of(U' '); if (!last) last = i; }
        added = (is.kind == Loudness::PATTERN ? is.line : int(last)) + 1;
        part.insert(part.begin() + added, Text(indent, U' ') + (is.kind == Loudness::PATTERN ? U"gain * " : U"gain ") + number);
    }
    return part;
}

// The sound engine takes "gain" to the fourth power, so .5 is not half as loud but 24 dB quieter.
inline std::string decibels(double gain) {
    if (gain <= 0) return "off";
    const double db = std::round(80 * std::log10(gain) * 10) / 10;
    return (db > 0 ? "+" : "") + writeNumber(db == 0 ? 0 : db);
}

// ---- mute and solo: a line with only that word, right under the name of the part

inline bool saysAlone(const Text& line, size_t indent, const Text& word) {
    const std::string l = plain(line);
    const size_t at = l.find_first_not_of(' ');
    if (at != indent || line.compare(at, word.size(), word) != 0) return false;
    const size_t rest = l.find_first_not_of(' ', at + word.size());
    return rest == std::string::npos || (rest > at + word.size() && l[rest] == '#');
}

// Whether the part that starts at "first" says it.
inline bool saysWord(const std::vector<Text>& all, int first, const Text& word) {
    size_t indent = 0;
    for (size_t i = size_t(first) + 1; i < all.size() && (blank(all[i]) || all[i][0] == U' '); i++) {
        if (blank(all[i])) continue;
        if (!indent) indent = all[i].find_first_not_of(U' ');
        if (saysAlone(all[i], indent, word)) return true;
    }
    return false;
}

// Writes it there or takes it away. The line that came or went, or -1.
inline int setWord(std::vector<Text>& all, int first, const Text& word, bool on) {
    if (saysWord(all, first, word) == on) return -1;
    size_t indent = 0;
    int changed = -1;
    for (size_t i = size_t(first) + 1; i < all.size() && (blank(all[i]) || all[i][0] == U' '); i++) {
        if (blank(all[i])) continue;
        if (!indent) indent = all[i].find_first_not_of(U' ');
        if (on) break;
        if (saysAlone(all[i], indent, word)) { changed = int(i); all.erase(all.begin() + long(i--)); }
    }
    if (!on) return changed;
    all.insert(all.begin() + first + 1, Text(indent ? indent : 2, U' ') + word);
    return first + 1;
}

inline std::vector<Text> linesOf(const Text& t) {
    std::vector<Text> all;
    for (size_t at = 0; at < t.size();) {
        const size_t end = std::min(t.find(U'\n', at), t.size());
        all.push_back(t.substr(at, end - at));
        at = end + 1;
    }
    return all;
}
inline bool saysWord(const Text& block, const Text& word) { return saysWord(linesOf(block), 0, word); }
inline Text withWord(const Text& block, const Text& word, bool on) {
    std::vector<Text> all = linesOf(block);
    setWord(all, 0, word, on);
    Text t;
    for (const Text& l : all) t += l + U"\n";
    return t;
}

// Which parts are silent. "away" are the ones that the scene doesn't have. When
// one that it has says solo, only that is heard, whatever else is said.
inline std::map<std::string, bool> silenced(const std::map<std::string, Text>& code, const std::set<std::string>& away) {
    std::map<std::string, bool> all;
    std::set<std::string> alone;
    for (auto& p : code) if (!away.count(p.first) && saysWord(p.second, U"solo")) alone.insert(p.first);
    for (auto& p : code) all[p.first] = alone.empty() ? away.count(p.first) || saysWord(p.second, U"mute") : !alone.count(p.first);
    return all;
}

// ---- effects that a part shares with all others in its set

// Which of them the code uses: "room", "delay", "compress" and "sidechain".
inline std::set<std::string> sharedEffects(const Text& block) {
    static const std::map<std::string, std::string> WORDS = {{"room", "room"}, {"size", "room"}, {"roomsize", "room"}, {"dry", "room"}, {"delay", "delay"}, {"delaytime", "delay"},
        {"delayfeedback", "delay"}, {"compress", "compress"}, {"sidechain", "sidechain"}};
    std::set<std::string> all;
    const std::vector<Text> lines = linesOf(block);
    for (size_t i = 1; i < lines.size(); i++) {
        const std::string l = plain(lines[i]).substr(0, size_t(Compiler::comment(plain(lines[i]))));
        std::string word;
        for (char c : l + " ") {
            if (isalpha(static_cast<unsigned char>(c))) { word += c; continue; }
            if (auto it = WORDS.find(word); it != WORDS.end()) all.insert(it->second);
            word.clear();
        }
    }
    return all;
}

// "a", "a and b", "a, b and c"
inline std::string listed(const std::vector<std::string>& all) {
    std::string s;
    for (size_t i = 0; i < all.size(); i++) s += (!i ? "" : i + 1 == all.size() ? " and " : ", ") + all[i];
    return s;
}

// ---- which part makes the others dip

// The line of a part with "sidechain" and what follows, or -1. Also one that is switched off, if asked.
inline int sidechainLine(const std::vector<Text>& part, bool leads, bool alsoOff = false) {
    for (size_t i = 1; i < part.size(); i++) {
        std::string l = plain(part[i]);
        size_t from = l.find_first_not_of(' ');
        if (from == std::string::npos) continue;
        if (l[from] == '#') { if (!alsoOff) continue; from = std::min(l.find_first_not_of("# ", from), l.size()); }
        else l.resize(Compiler::comment(l));
        if (l.compare(from, 10, "sidechain ") != 0) continue;
        if ((l.find("control", from) != std::string::npos) == leads) return int(i);
    }
    return -1;
}

inline std::vector<Text> withoutSidechain(std::vector<Text> part, bool leads) {
    for (int i; (i = sidechainLine(part, leads)) >= 0;) {
        const size_t indent = part[size_t(i)].find_first_not_of(U' ');
        size_t end = size_t(i) + 1;
        while (end < part.size() && !blank(part[end]) && part[end].find_first_not_of(U' ') > indent) end++;
        part.erase(part.begin() + i, part.begin() + long(end));
    }
    return part;
}

inline std::vector<Text> withSidechain(std::vector<Text> part, const Text& value) {
    size_t indent = 2;
    for (size_t i = part.size(); i-- > 1;) if (!blank(part[i])) indent = part[i].find_first_not_of(U' ');
    part.push_back(Text(indent, U' ') + U"sidechain " + value);
    return part;
}

// ---- the parts of a scene

struct ScenePart {
    std::string name;
    int line;                                 // of the scene, from 0
    size_t from, to;
    int last;                                 // of the lines under it
    bool changed;                             // the scene does something to it
};

inline std::vector<ScenePart> sceneParts(const std::vector<Text>& code) {
    std::vector<ScenePart> all;
    size_t indent = 0, group = 0;             // where the parts of the last line start in the list
    for (int i = 0; i < int(code.size()); i++) {
        std::string l = plain(code[size_t(i)]);
        l.resize(Compiler::comment(l));
        size_t at = l.find_first_not_of(' ');
        if (at == std::string::npos) continue;
        if (!i) {
            at = l.find(':');
            if (at == std::string::npos) continue;
            at++;
        } else {
            if (!indent) indent = at;
            if (at > indent) {
                for (size_t k = group; k < all.size(); k++) { all[k].last = i; all[k].changed = true; }
                continue;
            }
        }
        group = all.size();
        const size_t colon = std::min(l.find(':', at), l.size());
        const bool changed = l.find_first_not_of(' ', std::min(colon + 1, l.size())) != std::string::npos;
        while ((at = l.find_first_not_of(' ', at)) < colon) {
            const size_t to = std::min(l.find_first_of(" :", at), l.size());
            all.push_back({l.substr(at, to - at), i, at, to, i, changed});
            at = to;
        }
    }
    return all;
}

// What the scene does to a part, as lines of their own.
inline std::vector<Text> changesIn(const std::vector<Text>& code, const std::string& part) {
    std::vector<Text> out;
    for (const ScenePart& p : sceneParts(code)) {
        if (p.name != part || !p.changed) continue;
        const Text& l = code[size_t(p.line)];
        const std::string s = plain(l);
        const size_t end = Compiler::comment(s), colon = s.find(':', p.to);
        const size_t from = p.line && colon < end ? s.find_first_not_of(' ', colon + 1) : std::string::npos;
        if (from < end) out.push_back(l.substr(from, s.find_last_not_of(' ', end - 1) + 1 - from));
        size_t least = Text::npos;
        for (int i = p.line + 1; i <= p.last; i++) if (!blank(code[size_t(i)])) least = std::min(least, code[size_t(i)].find_first_not_of(U' '));
        for (int i = p.line + 1; i <= p.last; i++) if (!blank(code[size_t(i)])) out.push_back(code[size_t(i)].substr(least));
    }
    return out;
}

inline std::vector<Text> withoutPart(std::vector<Text> code, const std::string& part) {
    const std::vector<ScenePart> all = sceneParts(code);
    for (const ScenePart& p : all) {
        if (p.name != part) continue;
        Text& l = code[size_t(p.line)];
        const auto beside = std::count_if(all.begin(), all.end(), [&](const ScenePart& q) { return q.line == p.line; });
        if (beside == 1 && p.line) { code.erase(code.begin() + p.line, code.begin() + p.last + 1); break; }
        if (beside == 1) { l.erase(l.find(U':')); break; }
        size_t from = p.from, to = p.to;
        while (to < l.size() && l[to] == U' ') to++;
        if (to == l.size() || l[to] == U':' || l[to] == U'#') { to = p.to; while (from && l[from - 1] == U' ') from--; }       // the last one
        l.erase(from, to - from);
        break;
    }
    return code;
}

inline std::vector<Text> withPart(std::vector<Text> code, const std::string& part, const std::vector<Text>& changes = {}) {
    std::vector<ScenePart> all = sceneParts(code);
    auto is = [&](const ScenePart& p) { return p.name == part; };
    if (std::any_of(all.begin(), all.end(), is)) {
        if (changes.empty()) return code;
        code = withoutPart(code, part);
        all = sceneParts(code);
    }
    size_t indent = 2;
    for (size_t i = code.size(); i-- > 1;) if (!blank(code[i])) indent = std::min(code[i].find_first_not_of(U' '), i + 1 == code.size() ? Text::npos : indent);
    for (const ScenePart& p : all) if (p.line) indent = plain(code[size_t(p.line)]).find_first_not_of(' ');
    if (changes.empty())                       // next to others that nothing is done to
        for (size_t i = all.size(); i-- > 0;) {
            Text& l = code[size_t(all[i].line)];
            if (!all[i].line || all[i].changed || l.size() + part.size() > 40 || l.find_first_of(U":#") != Text::npos) continue;
            l.erase(l.find_last_not_of(U' ') + 1);
            l += U" " + decode(part);
            return code;
        }
    code.push_back(Text(indent, U' ') + decode(part));
    for (const Text& c : changes) code.push_back(Text(indent + 2, U' ') + c);
    return code;
}

// ---- the whole piece

struct Shape {
    enum Kind { OTHER, PART, SOUND, SCENE };
    struct Unit {
        Kind kind = OTHER;
        std::string name;
        int first = 0, last = 0, gap = 0;     // gap: the last of the empty lines after it
        std::vector<std::string> users;       // of a sound: the parts that play it
        int owner = -1;                       // the first of them
        bool tied = false;                    // it stands right under that one
        std::vector<ScenePart> parts;         // of a scene
        bool has(const std::string& part) const { return std::any_of(parts.begin(), parts.end(), [&](const ScenePart& p) { return p.name == part; }); }
    };
    std::vector<Unit> units;
    std::vector<int> at;                      // the unit of each line, or -1

    const Unit* find(Kind kind, const std::string& name) const {
        for (const Unit& u : units) if (u.kind == kind && u.name == name) return &u;
        return nullptr;
    }
    std::vector<const Unit*> all(Kind kind) const {
        std::vector<const Unit*> out;
        for (const Unit& u : units) if (u.kind == kind) out.push_back(&u);
        return out;
    }
    // The last unit that goes with one: a part's sounds stay with it.
    size_t endOf(const Unit& u) const {
        size_t i = size_t(&u - units.data());
        while (u.kind == PART && i + 1 < units.size() && units[i + 1].tied) i++;
        return i;
    }
};

inline Shape shapeOf(const std::vector<Text>& lines) {
    Shape s;
    s.at.assign(lines.size(), -1);
    for (int i = 0; i < int(lines.size()); i++) {
        const Text& l = lines[size_t(i)];
        if (!blank(l) && l[0] != U' ') {
            Shape::Unit u;
            const std::string p = plain(l);
            u.first = u.last = u.gap = i;
            u.name = Compiler::partName(p);
            if (!u.name.empty()) u.kind = Shape::PART;
            else for (auto& [word, kind] : {std::pair("synth ", Shape::SOUND), std::pair("scene ", Shape::SCENE)}) {
                if (p.compare(0, 6, word) != 0) continue;
                const size_t from = std::min(p.find_first_not_of(' ', 6), p.size());
                u.name = p.substr(from, p.find_first_of(kind == Shape::SCENE ? " :#" : " #", from) - from);
                if (!u.name.empty()) u.kind = kind;
            }
            s.units.push_back(u);
        }
        if (s.units.empty()) continue;
        s.at[size_t(i)] = int(s.units.size()) - 1;
        s.units.back().gap = i;
        if (!blank(l)) s.units.back().last = i;
    }
    for (size_t k = 0; k < s.units.size(); k++) {
        Shape::Unit& u = s.units[k];
        if (u.kind == Shape::SCENE) u.parts = sceneParts({lines.begin() + u.first, lines.begin() + u.last + 1});
        if (u.kind != Shape::PART) continue;
        for (const SoundText& t : soundTexts(lines, u.first, u.last))
            for (const SoundWord& w : soundWords(plain(lines[size_t(t.line)]), t.from, t.to))
                for (Shape::Unit& v : s.units) {
                    if (v.kind != Shape::SOUND || v.name != w.sound || std::find(v.users.begin(), v.users.end(), u.name) != v.users.end()) continue;
                    v.users.push_back(u.name);
                    if (v.owner < 0) v.owner = int(k);
                }
    }
    for (size_t k = 1; k < s.units.size(); k++) {
        Shape::Unit& u = s.units[k];
        const Shape::Unit& before = s.units[k - 1];
        u.tied = u.kind == Shape::SOUND && u.owner >= 0 && (int(k) - 1 == u.owner || (before.tied && before.owner == u.owner));
    }
    return s;
}

// Puts each sound under the first part that plays it, and those that nobody
// plays at the end. "from" is where each line was, or -1 for a new one.
inline std::vector<Text> tidied(const std::vector<Text>& lines, std::vector<int>& from) {
    const Shape s = shapeOf(lines);
    std::vector<Text> out;
    from.clear();
    auto put = [&](int a, int b) { for (int i = a; i <= b; i++) { out.push_back(lines[size_t(i)]); from.push_back(i); } };
    auto gap = [&] { if (!out.empty() && !blank(out.back())) { out.push_back(U""); from.push_back(-1); } };
    // What is written right above a sound goes along
    std::vector<int> moves(s.units.size(), -1);                          // to the sound that takes it along
    for (size_t k = s.units.size(); k-- > 0;) {
        const Shape::Unit& u = s.units[k];
        if (u.kind == Shape::SOUND && !u.tied) moves[k] = int(k);
        else if (k + 1 < s.units.size() && moves[k + 1] >= 0 && u.gap == u.last && lines[size_t(u.first)][0] == U'#') moves[k] = moves[k + 1];
    }
    auto bring = [&](int owner) {
        for (size_t k = 0; k < s.units.size(); k++) {
            if (moves[k] < 0 || s.units[size_t(moves[k])].owner != owner) continue;
            if (owner < 0 && (k == 0 || moves[k - 1] != moves[k])) gap();
            put(s.units[k].first, s.units[k].last);
        }
    };
    if (!s.units.empty()) put(0, s.units[0].first - 1);
    for (size_t k = 0; k < s.units.size(); k++) {
        const Shape::Unit& u = s.units[k];
        if (moves[k] >= 0) continue;
        put(u.first, u.last);
        // Its sounds follow after the ones that are there already
        const int owner = u.kind == Shape::PART ? int(k) : u.tied ? u.owner : -1;
        const bool more = k + 1 < s.units.size() && s.units[k + 1].tied;
        const size_t was = out.size();
        if (owner >= 0 && !more) bring(owner);
        put(u.last + 1, u.gap);
        if (out.size() > was && u.gap == u.last && k + 1 < s.units.size()) gap();
    }
    bring(-1);
    if (s.units.empty()) put(0, int(lines.size()) - 1);
    return out;
}

// bass2 for bass, drop3 for drop2: the first that is free.
inline std::string copyName(const std::string& name, const std::function<bool(const std::string&)>& taken) {
    const size_t end = name.find_last_not_of("0123456789") + 1;
    const std::string word = end ? name.substr(0, end) : name;
    for (int i = 2;; i++) if (!taken(word + std::to_string(i))) return word + std::to_string(i);
}
