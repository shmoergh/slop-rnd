// Patches: sounds made of modules and wires, written in the code as
//
//   synth hauler
//     saw .8
//     lpf 550 follow env .5
//       res .3
//     env
//       decay .3
//     out .8
//
// The sources are mixed and go down through the effects to the output. Movers
// make no sound: any knob can follow one of them. This file knows the modules,
// reads and writes the code, and tells the sound engine what to build. Knobs
// are sent along with every note, so only new wires need building.

#pragma once

#include "live.hpp"
#include "pattern.hpp"

#include <cstring>
#include <set>

struct Mistake {
    std::string text;
    int line, column;
};

// How many slips of the finger lie between two words: a wrong, missing, extra
// or swapped letter.
inline size_t distance(const std::string& a, const std::string& b) {
    std::vector<std::vector<size_t>> d(a.size() + 1, std::vector<size_t>(b.size() + 1));
    for (size_t i = 0; i <= a.size(); i++)
        for (size_t j = 0; j <= b.size(); j++) {
            if (!i || !j) { d[i][j] = i + j; continue; }
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] != b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
        }
    return d[a.size()][b.size()];
}

// The closest of some words, as ". hurry?", or nothing when none is close.
inline std::string guess(const std::string& word, const std::vector<std::string>& all) {
    std::string best;
    size_t least = word.size() > 4 ? 3 : 2;    // so many mistakes are too many
    for (const std::string& w : all) { const size_t d = distance(word, w); if (d < least) { least = d; best = w; } }
    return best.empty() ? "" : ". " + best + "?";
}

// ---------------------------------------------------------------- Modules

struct Dial {
    enum Curve { LINEAR, LOG, WHOLE, CHOICE };

    std::string word;
    double low = 0, high = 1, preset = 0;
    Curve curve = LINEAR;
    std::string control;                       // a line in a part that sets this, by the sound engine's name
    std::vector<std::string> choices;

    double toAmount(double v) const {
        if (curve == CHOICE) return 0;
        if (curve == LOG) return std::clamp(std::log(std::max(v, low) / low) / std::log(high / low), 0.0, 1.0);
        return std::clamp((v - low) / (high - low), 0.0, 1.0);
    }
    double toValue(double a) const {
        a = std::clamp(a, 0.0, 1.0);
        double v = curve == LOG ? low * std::pow(high / low, a) : low + a * (high - low);
        return curve == WHOLE ? std::round(v) : v;
    }
};

struct Kind {
    enum Role { SOURCE, MOVER, EFFECT, SPACE, OUT };

    std::string word;
    Role role;
    bool bare;                                 // no value after the word itself
    std::vector<Dial> dials;                   // unless bare, the first is that value
    bool ready = false;                        // a synth of SuperDirt, used as it is
};

// The synths that come with SuperDirt, with the knobs they have and where those
// stand: name, lowest, highest, usual. "~" is one that feels even in ratios.
inline std::vector<Kind> readyKinds(const Dial& level, const Dial& octave, const Dial& tune) {
    static const char* const ALL[] = {
        "supersaw+ voice 0 1 .5 semitone -24 24 12 resonance 0 1 .2 rate~ .1 10 1 lfo 0 4 1 pitch1~ .1 10 1 decay 0 1 0",
        "supersquare+ voice 0 1 .5 semitone -24 24 12 resonance 0 1 .2 rate~ .1 10 1 lfo 0 4 1 pitch1~ .1 10 1 decay 0 1 0",
        "superpwm+ voice 0 1 .5 semitone -24 24 12 resonance 0 1 .2 rate~ .1 10 1 lfo 0 4 1 pitch1~ .1 10 1 decay 0 1 0",
        "supercomparator+ voice 0 1 .5 resonance 0 1 .5 rate~ .1 10 1 lfo 0 4 1 pitch1~ .1 10 1 decay 0 1 0",
        "superchip+ voice 0 2 0 slide -1 1 0 pitch2 .5 8 2 pitch3 .5 8 3 rate~ .1 10 1",
        "superreese+ voice 0 1 0 detune 0 4 0", "superhoover+ slide -1 1 0 decay 0 1 0",
        "superzow+ decay 0 1 0 slide 0 4 1 detune 0 4 1", "superpiano+ velocity 0 1 1 detune 0 1 .1 muffle 0 2 1 stereo 0 1 .2",
        "superhammond+ voice 0 9 0 perc 0 2 0 percf 1 4 2 vibrato 0 2 .5 vrate~ .1 20 7 decay 0 1 0",
        "supervibe+ decay 0 1 0 velocity 0 1 1 modamp 0 4 1 modfreq~ .1 20 7 detune 0 1 0", "supermandolin+ detune 0 1 .2",
        "superfork+", "supergong+ voice 0 1 0 decay~ .1 10 1", "superhex+ rate~ .1 10 1",
        "superprimes+ voice 0 1 0 detune 0 1 0 rate~ .1 10 1", "superwavemechanics+ voice 0 1 0 detune 0 1 0 resonance 0 1 0",
        "supertron+ voice 0 4 0 detune 0 1 0", "supergrind+ voice 0 1 0 detune 0 1 0 rate~ .1 10 1", "superstatic+", "supersiren+",
        "supernoise+ voice 0 1 0 pitch1~ .1 10 1 rate~ .1 10 1 resonance 0 1 0 slide -1 1 0", "psin+ modfreq~ 1 400 40", "imp+",
        "cyclo+ ratio .25 4 1", "gabor+ width .05 1 .3", "super808 voice 0 1 0 rate~ .1 10 1", "superkick pitch1~ .1 10 1 decay~ .1 10 1",
        "supersnare decay~ .1 10 1", "superhat", "superclap rate~ .1 10 1 pitch1~ .1 10 1", "soskick+ voice 0 10 1 pitch1 0 100 0",
        "sossnare+ voice 0 1 .385 semitone 0 1 .452 pitch1~ 200 8000 2000 resonance 0 1 .1", "sostoms+ voice 0 1 .5",
        "soshats+ pitch1~ 20 2000 238.5 resonance 0 4 1"};
    std::vector<Kind> all;
    for (const std::string line : ALL) {
        std::vector<std::string> w;
        for (size_t i = 0; i < line.size();) {
            size_t end = std::min(line.find(' ', i), line.size());
            w.push_back(line.substr(i, end - i));
            i = end + 1;
        }
        bool pitched = w[0].back() == '+';                     // the others don't care about the note
        if (pitched) w[0].pop_back();
        Kind k{w[0], Kind::SOURCE, false, {level}, true};
        for (size_t i = 1; i + 3 < w.size(); i += 4) {
            bool ratio = w[i].back() == '~';
            if (ratio) w[i].pop_back();
            Dial::Curve curve = ratio ? Dial::LOG : w[i] == "semitone" && w[0] != "sossnare" ? Dial::WHOLE : Dial::LINEAR;
            k.dials.push_back({w[i], atof(w[i + 1].c_str()), atof(w[i + 2].c_str()), atof(w[i + 3].c_str()), curve, w[i], {}});
        }
        if (pitched) { k.dials.push_back(octave); k.dials.push_back(tune); }
        all.push_back(k);
    }
    return all;
}

inline const std::vector<Kind>& kinds() {
    using D = Dial;
    static const D level{"level", 0, 1, .8, D::LINEAR, "", {}}, octave{"octave", -3, 3, 0, D::WHOLE, "", {}},
        tune{"tune", -12, 12, 0, D::WHOLE, "", {}}, detune{"detune", -1, 1, 0, D::LINEAR, "", {}};
    static const std::vector<Kind> all = [] {
    std::vector<Kind> own = {
        {"saw", Kind::SOURCE, false, {level, octave, tune, detune}},
        {"pulse", Kind::SOURCE, false, {level, {"width", .05, .95, .5, D::LINEAR, "", {}}, octave, tune, detune}},
        {"tri", Kind::SOURCE, false, {level, octave, tune, detune}},
        {"sine", Kind::SOURCE, false, {level, octave, tune, detune}},
        {"super", Kind::SOURCE, false, {level, {"spread", 0, 1, .3, D::LINEAR, "", {}}, octave, tune}},
        {"fm", Kind::SOURCE, false, {level, {"ratio", .5, 12, 2, D::LINEAR, "", {}}, {"depth", 0, 10, 2, D::LINEAR, "", {}}, octave, tune}},
        {"noise", Kind::SOURCE, false, {level, {"colour", 0, 1, 1, D::LINEAR, "", {}}}},
        {"sample", Kind::SOURCE, false, {{"sample", 0, 1, 0, D::CHOICE, "", {}}, {"n", 0, 63, 0, D::WHOLE, "", {}}, level,
                                         {"begin", 0, 1, 0, D::LINEAR, "begin", {}}, {"end", 0, 1, 1, D::LINEAR, "end", {}}, octave, tune}},
        {"lpf", Kind::EFFECT, false, {{"lpf", 30, 16000, 1200, D::LOG, "cutoff", {}}, {"res", 0, 1, .1, D::LINEAR, "resonance", {}},
                                       {"slope", 0, 1, 0, D::CHOICE, "", {"steep", "soft"}}}},
        {"hpf", Kind::EFFECT, false, {{"hpf", 20, 8000, 200, D::LOG, "hcutoff", {}}, {"res", 0, 1, .1, D::LINEAR, "hresonance", {}}}},
        {"bpf", Kind::EFFECT, false, {{"bpf", 30, 12000, 800, D::LOG, "bandf", {}}, {"res", 0, 1, .3, D::LINEAR, "bandq", {}}}},
        {"drive", Kind::EFFECT, false, {{"drive", 0, 1, .3, D::LINEAR, "shape", {}}}},
        {"fold", Kind::EFFECT, false, {{"fold", 0, 1, .3, D::LINEAR, "", {}}}},
        {"crush", Kind::EFFECT, false, {{"crush", 1, 16, 8, D::LINEAR, "crush", {}}}},
        {"chorus", Kind::EFFECT, false, {{"chorus", 0, 1, .4, D::LINEAR, "", {}}, {"rate", .05, 8, .5, D::LOG, "", {}}}},
        {"room", Kind::SPACE, false, {{"room", 0, 1, .3, D::LINEAR, "room", {}}, {"size", 0, 1, .6, D::LINEAR, "size", {}}}},
        {"delay", Kind::SPACE, false, {{"delay", 0, .9, .3, D::LINEAR, "delay", {}}, {"time", .02, 1, .25, D::LOG, "delaytime", {}},
                                       {"feedback", 0, .9, .4, D::LINEAR, "delayfeedback", {}}}},
        {"env", Kind::MOVER, true, {{"attack", .001, 4, .001, D::LOG, "", {}}, {"decay", .005, 4, .3, D::LOG, "", {}},
                                    {"sustain", 0, 1, 0, D::LINEAR, "", {}}, {"release", .005, 4, .1, D::LOG, "", {}}}},
        {"lfo", Kind::MOVER, false, {{"lfo", .125, 32, 1, D::LOG, "", {}},
                                     {"shape", 0, 1, 0, D::CHOICE, "", {"sine", "tri", "saw", "square", "random"}}}},
        {"drift", Kind::MOVER, false, {{"drift", .125, 32, 2, D::LOG, "", {}}}},
        {"out", Kind::OUT, false, {level, {"attack", .001, 4, .001, D::LOG, "attack", {}}, {"decay", .005, 4, .3, D::LOG, "decay", {}},
                                   {"sustain", 0, 1, .7, D::LINEAR, "", {}}, {"release", .005, 4, .1, D::LOG, "release", {}}}},
    };
    for (const Kind& k : readyKinds(level, octave, tune)) own.push_back(k);
    return own;
    }();
    return all;
}

inline const Kind* kindOf(const std::string& word) {
    for (const Kind& k : kinds()) if (k.word == word) return &k;
    return nullptr;
}

// ---------------------------------------------------------------- One sound

struct Follow { std::string mover; double amount; };

struct Position {                              // where a dial of a module stands
    double value = 0;
    std::string choice;
    std::vector<Follow> follows;
    int knob = 0, use = -1;                    // the knob that turns it, or 0
    Range range;                               // what that knob goes through
    bool written = false;                      // in the code, even when it is the usual value
    std::string comment;
    std::vector<std::string> above;            // comment lines before it
};

struct Module {
    const Kind* kind = nullptr;
    std::string id;                            // "saw", "saw2"
    std::vector<Position> dials;
    std::string into;                          // the effect a source goes to, or empty for the first
    std::string comment;
    std::vector<std::string> above;

    explicit Module(const Kind* k) : kind(k) {
        for (const Dial& d : k->dials) {
            Position p;
            p.value = d.preset;
            if (d.curve == Dial::CHOICE) p.choice = d.choices.empty() ? "breaks125" : d.choices[0];
            dials.push_back(p);
        }
        if (!k->bare) dials[0].written = true;
    }
    bool is(Kind::Role r) const { return kind->role == r; }
};

inline std::string writeNumber(double v) {
    char s[32];
    snprintf(s, sizeof s, std::fabs(v) >= 100 ? "%.0f" : std::fabs(v) >= 10 ? "%.1f" : std::fabs(v) >= 1 ? "%.2f" : "%.3f", v);
    std::string t = s;
    if (t.find('.') != std::string::npos) {
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
    }
    if (t == "-0") t = "0";
    if (t.size() > 1 && t[0] == '0') t.erase(0, 1);
    if (t.size() > 2 && t.compare(0, 2, "-0") == 0) t.erase(1, 1);
    return t;
}

class Patch {
public:
    static constexpr size_t MOST = 16;

    std::string name;
    std::vector<Module> modules;
    std::map<std::string, double> seconds;     // how long the samples are, by module

    Module* find(const std::string& id) {
        for (Module& m : modules) if (m.id == id) return &m;
        return nullptr;
    }
    const Module* find(const std::string& id) const { return const_cast<Patch*>(this)->find(id); }

    // The way of the sound: the effects as written, then room and delay, then out.
    std::vector<const Module*> chain() const {
        std::vector<const Module*> all;
        for (auto role : {Kind::EFFECT, Kind::SPACE, Kind::OUT}) for (const Module& m : modules) if (m.is(role)) all.push_back(&m);
        return all;
    }
    // Where a source goes in. Room and delay always take everything.
    std::string goesInto(const Module& source) const {
        const Module* wanted = source.into.empty() ? nullptr : find(source.into);
        if (wanted && (wanted->is(Kind::EFFECT) || wanted->is(Kind::OUT))) return wanted->id;
        for (const Module* m : chain()) if (m->is(Kind::EFFECT) || m->is(Kind::OUT)) return m->id;
        return "out";
    }

    // ---- editing

    // Adds a module at a sensible place and returns its name.
    std::string add(const std::string& word) {
        const Kind* k = kindOf(word);
        if (!k || modules.size() >= MOST || (k->role == Kind::SPACE && find(word)) || k->role == Kind::OUT) return "";
        size_t at = 0;
        for (size_t i = 0; i < modules.size(); i++) if (modules[i].kind->role != Kind::OUT && order(modules[i].kind->role) <= order(k->role)) at = i + 1;
        Module m(k);
        m.id = "?";
        modules.insert(modules.begin() + long(at), m);
        rename();
        return modules[at].id;
    }

    void remove(const std::string& id) {
        const Module* m = find(id);
        if (!m || m->is(Kind::OUT)) return;
        for (Module& other : modules) {
            if (other.into == id) other.into.clear();
            for (Position& p : other.dials)
                p.follows.erase(std::remove_if(p.follows.begin(), p.follows.end(), [&](const Follow& f) { return f.mover == id; }), p.follows.end());
        }
        modules.erase(modules.begin() + (m - &modules[0]));
        rename();
    }

    // Lets a dial follow a mover. False if it does so already or cannot.
    bool follow(const std::string& mover, const std::string& id, size_t dial, double amount = .3) {
        Module *from = find(mover), *to = find(id);
        if (!from || !to || !from->is(Kind::MOVER) || !canFollow(*to, dial)) return false;
        Position& p = to->dials[dial];
        for (const Follow& f : p.follows) if (f.mover == mover) return false;
        if (p.follows.size() >= 3) return false;
        p.follows.push_back({mover, amount});
        return true;
    }
    static bool canFollow(const Module& m, size_t dial) {
        if (dial >= m.dials.size() || m.is(Kind::MOVER) || m.is(Kind::SPACE)) return false;
        const Dial& d = m.kind->dials[dial];
        return d.curve != Dial::CHOICE && d.word != "n" && !(m.is(Kind::OUT) && dial > 0);
    }
    // The dial a wire to a module as a whole goes to.
    static size_t mainDial(const Module& m) { return m.kind->word == "sample" ? 2 : 0; }

    // Puts one effect right before another.
    bool moveBefore(const std::string& id, const std::string& other) {
        const Module *a = find(id), *b = find(other);
        if (!a || !b || a == b || !a->is(Kind::EFFECT) || !b->is(Kind::EFFECT)) return false;
        size_t from = size_t(a - &modules[0]), to = size_t(b - &modules[0]);
        Module m = modules[from];
        modules.erase(modules.begin() + long(from));
        modules.insert(modules.begin() + long(to), m);      // takes its place, from either side
        rename();
        return true;
    }

    // ---- code

    static Patch read(const std::vector<std::string>& code);
    std::vector<std::string> write() const {
        std::vector<std::string> out{"synth " + name + comment};
        for (const Module& m : modules) {
            for (const std::string& c : m.above) out.push_back("  " + c);
            out.push_back("  " + m.kind->word + (m.kind->bare ? "" : " " + value(m, 0)) + m.comment);
            for (size_t i = m.kind->bare ? 0 : 1; i < m.dials.size(); i++) {
                const Position& p = m.dials[i];
                const Dial& d = m.kind->dials[i];
                bool usual = d.curve == Dial::CHOICE ? p.choice == d.choices[0] : writeNumber(p.value) == writeNumber(d.preset);
                if (usual && !p.written && !p.knob && p.follows.empty()) continue;
                for (const std::string& c : p.above) out.push_back("    " + c);
                out.push_back("    " + d.word + " " + value(m, i) + p.comment);
            }
            if (!m.into.empty()) out.push_back("    into " + m.into);
        }
        for (const std::string& c : below) out.push_back("  " + c);
        return out;
    }

    // ---- the sound engine

    // Sent as "s", so that it can't clash with a folder of samples.
    // What the sound engine calls it. The other name is for a version that is
    // built while this one still plays.
    bool spare = false;
    std::string engineName() const { return (spare ? "y_" : "z_") + name; }
    // Not one letter before the "_": SuperCollider would leave that out.
    static std::string argument(const Module& m, size_t dial, const std::string& mover = "") {
        return "zz_" + m.id + "_" + m.kind->dials[dial].word + (mover.empty() ? "" : "_" + mover);
    }

    // What to build, as a flat list for sclang, see bench/synths.scd. It is the
    // same for as long as only knobs are turned.
    std::vector<Atom> description() const {
        std::vector<Atom> out{Atom(engineName())};
        auto say = [&](const std::string& s) { Atom a; a.word = s; out.push_back(a); };
        for (auto role : {Kind::MOVER, Kind::SOURCE, Kind::EFFECT, Kind::OUT})
            for (const Module& m : modules) {
                if (!m.is(role)) continue;
                say("module");
                say(m.kind->word);
                say(m.id);
                say(role == Kind::SOURCE ? goesInto(m) : "-");
                for (size_t i = 0; i < m.dials.size(); i++) {
                    const Dial& d = m.kind->dials[i];
                    if (d.curve == Dial::CHOICE || d.word == "n") {
                        say("choice");
                        say(d.word);
                        say(d.curve == Dial::CHOICE ? m.dials[i].choice : std::to_string(int(m.dials[i].value)));
                        continue;
                    }
                    say("dial");
                    say(d.word);
                    say(argument(m, i));
                    out.push_back(Atom(d.low));
                    out.push_back(Atom(d.high));
                    out.push_back(Atom(double(d.curve)));
                    for (const Follow& f : m.dials[i].follows) { say("follow"); say(f.mover); say(argument(m, i, f.mover)); }
                }
            }
        say("end");
        return out;
    }

    // Adds what the sound needs to know for one note. "length" is how long the
    // key is held; the note lasts longer when it fades out slowly.
    // "key" is the lowest note, from middle c.
    void prepare(Controls& c, double length, double key = 0) const {
        auto it = c.find("sustain");
        if (it != c.end()) length = it->second.number;
        else if ((it = c.find("legato")) != c.end()) length *= it->second.number;
        else if (double whole = sampleLength(c, key)) length = whole;
        bool ownDecay = false;                                 // then "decay" is not about the output
        for (const Module& m : modules) for (const Dial& d : m.kind->dials) ownDecay = ownDecay || (m.kind->ready && d.word == "decay");
        c.erase("legato");
        std::set<std::string> used;
        double attack = 0, decay = 0, release = 0;
        for (const Module& m : modules)
            for (size_t i = 0; i < m.dials.size(); i++) {
                const Dial& d = m.kind->dials[i];
                if (d.curve == Dial::CHOICE || d.word == "n") continue;
                double v = m.dials[i].value;
                int use = m.dials[i].use;
                if (m.dials[i].knob) v = m.dials[i].range.value(knobs.at(m.dials[i].knob));
                if (m.kind->word == "sample" && (d.word == "begin" || d.word == "end")) {
                    c[argument(m, i)] = Atom(piece(m, c, d.word == "end"));
                    for (const Follow& f : m.dials[i].follows) c[argument(m, i, f.mover)] = Atom(f.amount);
                    if (c.count(d.word)) used.insert(d.word);
                    continue;
                }
                auto own = d.control.empty() ? c.end() : c.find(d.control);
                if (m.is(Kind::OUT) && ownDecay && d.word == "decay") own = c.end();
                if (own != c.end() && own->second.numeric) {
                    v = own->second.number;
                    use = own->second.live;
                    if (!m.kind->ready) used.insert(d.control);    // SuperDirt gives those to its effects as well
                }
                if (m.is(Kind::SPACE)) { c[d.control] = Atom(v); used.erase(d.control); continue; }
                if (m.is(Kind::OUT) && d.word == "attack") attack = v;
                if (m.is(Kind::OUT) && d.word == "decay") decay = v;
                if (m.is(Kind::OUT) && d.word == "release") release = v;
                Atom& amount = c[argument(m, i)] = Atom(d.toAmount(v));
                // From a knob, the sound engine follows it by itself.
                const bool steady = m.is(Kind::MOVER) || (m.is(Kind::OUT) && i > 0);
                const int bus = steady ? -1 : knobs.bus(use, Knobs::DIAL, {d.low, d.high}, d.curve == Dial::LOG);
                if (bus >= 0) amount = Atom("c" + std::to_string(bus));
                for (const Follow& f : m.dials[i].follows) c[argument(m, i, f.mover)] = Atom(f.amount);
            }
        for (const std::string& u : used) c.erase(u);          // done here, not once more by SuperDirt
        c["held"] = Atom(length);
        c["sustain"] = Atom(std::max(length, attack + decay) + release + .03);
        c["s"] = Atom(engineName());
        c["s"].numeric = false;
    }

private:
    // A sound made of samples only plays them to their end, like samples do.
    // A part's own begin and end, as slice makes them, are inside the piece that
    // the knobs of the sample leave.
    static double piece(const Module& m, const Controls& c, bool end) {
        const double from = m.dials[3].value, to = m.dials[4].value;
        auto it = c.find(end ? "end" : "begin");
        const double at = it != c.end() && it->second.numeric ? it->second.number : end;
        return std::clamp(from + at * (to - from), 0.0, 1.0);
    }

    double sampleLength(const Controls& c, double key) const {
        auto given = [&](const char* name, double usual) {
            auto it = c.find(name);
            return it != c.end() && it->second.numeric ? it->second.number : usual;
        };
        double longest = 0;
        for (const Module& m : modules) {
            if (!m.is(Kind::SOURCE)) continue;
            auto known = seconds.find(m.id);
            if (m.kind->word != "sample" || known == seconds.end()) return 0;
            double rate = std::pow(2, (key + 12 * m.dials[5].value + m.dials[6].value) / 12) * std::fabs(given("speed", 1));
            double part = std::fabs(piece(m, c, true) - piece(m, c, false));
            longest = std::max(longest, known->second * part / std::max(rate, .01));
        }
        return std::min(longest, 60.0);
    }

    std::string comment;
    std::vector<std::string> below;

    static int order(Kind::Role r) { return r == Kind::SOURCE ? 0 : r == Kind::EFFECT ? 1 : r == Kind::SPACE ? 2 : r == Kind::MOVER ? 3 : 4; }

    static std::string value(const Module& m, size_t dial) {
        const Position& p = m.dials[dial];
        std::string out = m.kind->dials[dial].curve == Dial::CHOICE ? p.choice : writeNumber(p.value);
        if (p.knob) {
            const bool whole = p.range == Range{} && m.kind->dials[dial].low == 0 && m.kind->dials[dial].high == 1;
            out = "knob " + std::to_string(p.knob) + (whole ? "" : " " + writeNumber(p.range.low) + " to " + writeNumber(p.range.high)) + " at " + out;
        }
        for (const Follow& f : p.follows) out += " follow " + f.mover + " " + writeNumber(f.amount);
        return out;
    }

    // Numbers the modules in order, and keeps the wires on the right ones.
    void rename() {
        std::map<std::string, int> count;
        std::map<std::string, std::string> names;
        for (Module& m : modules) {
            int n = ++count[m.kind->word];
            std::string id = m.kind->word + (n > 1 ? std::to_string(n) : "");
            names[m.id] = id;
            m.id = id;
        }
        for (Module& m : modules) {
            if (!m.into.empty()) m.into = names.count(m.into) ? names[m.into] : "";
            for (Position& p : m.dials) for (Follow& f : p.follows) if (names.count(f.mover)) f.mover = names[f.mover];
        }
    }
    friend class PatchReader;
};

// ---------------------------------------------------------------- Reading

class PatchReader {
public:
    explicit PatchReader(const std::vector<std::string>& lines) : code(lines) {}

    Patch read() {
        size_t n = 0;
        while (n < code.size() && blank(code[n])) n++;
        std::string head = split(n);
        words = pieces(head);
        if (words.size() < 2) fail("a synth needs a name, like: synth hauler", n, 0);
        if (words.size() > 2) fail("the name of a synth is one word", n, words[2].at);
        for (char c : words[1].text) if (!strchr("abcdefghijklmnopqrstuvwxyz0123456789", c) || !(words[1].text[0] >= 'a'))
            fail("the name of a synth has only small letters and numbers", n, words[1].at);
        if (words[1].text.size() > 20) fail("this name is too long", n, words[1].at);
        out.name = words[1].text;
        out.comment = note;

        size_t outer = 0, inner = 0;
        std::vector<std::string> above;
        for (n++; n < code.size(); n++) {
            if (blank(code[n])) continue;
            size_t indent = code[n].find_first_not_of(' ');
            if (code[n][indent] == '#') { above.push_back(code[n].substr(indent)); continue; }
            words = pieces(split(n));
            if (!indent) fail("this line should start under the one above it", n, 0);
            if (!outer) outer = indent;
            if (indent == outer) { inner = 0; module(n, above); }
            else {
                if (!inner) inner = indent;
                if (indent != inner || indent < outer) fail("this line should start under the one above it", n, indent);
                dial(n, above);
            }
            above.clear();
        }
        out.below = above;
        finish();
        return out;
    }

private:
    struct Piece { std::string text; size_t at; };
    struct Wire { size_t line, at; std::string to; bool mover; };

    const std::vector<std::string>& code;
    Patch out;
    std::vector<Piece> words;
    std::string note;                          // the comment at the end of the line
    std::vector<Wire> wires;                   // checked when all modules are known

    [[noreturn]] static void fail(const std::string& text, size_t line, size_t at) { throw Mistake{text, int(line), int(at)}; }
    static bool blank(const std::string& s) { return s.find_first_not_of(' ') == std::string::npos; }

    std::string split(size_t n) {
        const std::string& l = code[n];
        size_t end = l.size();
        for (size_t i = 1; i < l.size(); i++) if (l[i] == '#' && l[i - 1] == ' ') { end = i; break; }
        note = end < l.size() ? " " + l.substr(end) : "";
        return l.substr(0, end);
    }

    static std::vector<Piece> pieces(const std::string& s) {
        std::vector<Piece> all;
        for (size_t i = 0; (i = s.find_first_not_of(' ', i)) != std::string::npos;) {
            size_t end = std::min(s.find(' ', i), s.size());
            all.push_back({s.substr(i, end - i), i});
            i = end;
        }
        return all;
    }

    static std::string list(const std::vector<std::string>& all) {
        std::string s;
        for (const std::string& w : all) s += (s.empty() ? "" : ", ") + w;
        return s;
    }

    void module(size_t n, const std::vector<std::string>& above) {
        const Kind* k = kindOf(words[0].text);
        if (!k) {
            std::vector<std::string> known;
            for (const Kind& kind : kinds()) if (!kind.ready) known.push_back(kind.word);
            std::vector<std::string> all;
            for (const Kind& kind : kinds()) all.push_back(kind.word);
            const std::string close = guess(words[0].text, all);
            if (!close.empty()) fail("no module called " + words[0].text + close, n, words[0].at);
            fail("no module called " + words[0].text + ". There are: " + list(known) + ", and synths like supersaw", n, words[0].at);
        }
        if (out.modules.size() >= Patch::MOST) fail("a synth has at most 16 modules", n, words[0].at);
        if (k->role == Kind::SPACE || k->role == Kind::OUT)
            for (const Module& m : out.modules) if (m.kind == k) fail("there is one " + k->word + " in a synth", n, words[0].at);
        Module m(k);
        int same = 1;
        for (const Module& other : out.modules) same += other.kind == k;
        m.id = k->word + (same > 1 ? std::to_string(same) : "");
        m.comment = note;
        m.above = above;
        out.modules.push_back(m);
        if (k->bare) {
            if (words.size() > 1) fail(k->word + " has no value itself. Write attack, decay, sustain or release under it", n, words[1].at);
        } else if (words.size() > 1) set(n, 0);
    }

    void dial(size_t n, const std::vector<std::string>& above) {
        Module& m = out.modules.back();
        const std::string& w = words[0].text;
        if (w == "into") {
            if (!m.is(Kind::SOURCE)) fail("only something that makes sound goes into something else", n, words[0].at);
            if (words.size() != 2) fail("into needs the name of an effect, like: into drive", n, words[0].at);
            m.into = words[1].text;
            wires.push_back({n, words[1].at, m.into, false});
            return;
        }
        for (size_t i = m.kind->bare ? 0 : 1; i < m.dials.size(); i++)
            if (m.kind->dials[i].word == w) {
                m.dials[i].written = true;
                m.dials[i].comment = note;
                m.dials[i].above = above;
                set(n, i);
                return;
            }
        std::vector<std::string> known;
        for (size_t i = m.kind->bare ? 0 : 1; i < m.dials.size(); i++) known.push_back(m.kind->dials[i].word);
        if (m.is(Kind::SOURCE)) known.push_back("into");
        const std::string close = guess(w, known);
        if (!close.empty()) fail(m.kind->word + " has no " + w + close, n, words[0].at);
        fail(m.kind->word + " has no " + w + (known.empty() ? "" : ". It has: " + list(known)), n, words[0].at);
    }

    double number(size_t n, size_t i, const std::string& after) {
        if (i >= words.size()) fail(after + " needs a number after it", n, words.back().at);
        Atom a(words[i].text);
        if (!a.numeric) fail(after + " needs a number, not " + words[i].text, n, words[i].at);
        return a.number;
    }

    // Reads "550 follow env .5 follow lfo .2" for one dial.
    void set(size_t n, size_t dial) {
        Module& m = out.modules.back();
        const Dial& d = m.kind->dials[dial];
        Position& p = m.dials[dial];
        if (words.size() < 2) fail(d.word + " needs a value after it", n, words[0].at);
        size_t next = 2;
        if (d.curve == Dial::CHOICE) {
            p.choice = words[1].text;
            size_t colon = p.choice.find(':');
            if (d.word == "sample" && colon != std::string::npos) {
                Atom number(p.choice.substr(colon + 1));
                m.dials[1].value = number.numeric ? number.number : 0;
                m.dials[1].written = true;
                p.choice.resize(colon);
            }
            if (!d.choices.empty() && std::find(d.choices.begin(), d.choices.end(), p.choice) == d.choices.end())
                fail(d.word + " can be: " + list(d.choices), n, words[1].at);
        } else if (words[1].text == "knob") {
            const std::string line = split(n);
            KnobText k;
            findKnob(line, k);
            if (!k.wrong.empty()) fail(k.wrong, n, k.wrongAt);
            if (d.word == "n") fail("n can't be turned by a knob", n, words[1].at);
            if (!k.ranged && (d.low != 0 || d.high != 1))
                fail("say how far, like: " + d.word + " knob " + std::to_string(k.knob) + " " + writeNumber(d.low) + " to " + writeNumber(d.high), n, words[1].at);
            for (double end : {k.range.low, k.range.high})
                if (end < d.low - 1e-9 || end > d.high + 1e-9) fail(d.word + " goes from " + writeNumber(d.low) + " to " + writeNumber(d.high), n, words[1].at);
            p.knob = k.knob;
            p.range = k.range;
            p.use = knobs.use(k.knob, k.range);
            p.value = k.placed ? k.at : k.range.value(knobs.at(k.knob));
            next = 3 + (k.ranged ? 3 : 0) + (k.placed ? 2 : 0);
        } else {
            p.value = number(n, 1, d.word);
            if (p.value < d.low - 1e-9 || p.value > d.high + 1e-9)
                fail(d.word + " goes from " + writeNumber(d.low) + " to " + writeNumber(d.high), n, words[1].at);
        }
        for (size_t i = next; i < words.size(); i += 3) {
            if (words[i].text != "follow") fail("after a value I know only: follow env .5", n, words[i].at);
            if (i + 1 >= words.size()) fail("follow needs a mover, like: follow env .5", n, words[i].at);
            if (!Patch::canFollow(m, dial)) fail(d.word + " can't follow anything", n, words[i].at);
            for (const Follow& f : p.follows) if (f.mover == words[i + 1].text) fail(d.word + " follows " + f.mover + " already", n, words[i + 1].at);
            double amount = number(n, i + 2, "follow " + words[i + 1].text);
            if (std::fabs(amount) > 1) fail("follow goes from -1 to 1", n, words[i + 2].at);
            p.follows.push_back({words[i + 1].text, amount});
            wires.push_back({n, words[i + 1].at, words[i + 1].text, true});
            if (p.follows.size() > 3) fail("a knob can follow 3 movers", n, words[i].at);
        }
    }

    void finish() {
        for (const Wire& w : wires) {
            const Module* m = out.find(w.to);
            if (w.mover && (!m || !m->is(Kind::MOVER))) fail("there is no mover called " + w.to + " here. Add a line like: env", w.line, w.at);
            if (!w.mover && (!m || !(m->is(Kind::EFFECT) || m->is(Kind::OUT)))) fail("there is no effect called " + w.to + " here", w.line, w.at);
        }
        bool sounds = false;
        for (const Module& m : out.modules) sounds = sounds || m.is(Kind::SOURCE);
        if (!sounds) fail("this synth makes no sound yet. Add a line like: saw", 0, 0);
        if (!out.find("out")) {
            Module m(kindOf("out"));
            m.id = "out";
            out.modules.push_back(m);
        }
    }
};

inline Patch Patch::read(const std::vector<std::string>& code) { return PatchReader(code).read(); }
