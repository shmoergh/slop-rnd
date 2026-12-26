// The sound page: one synth as modules and wires.

#pragma once

#include "app.hpp"

// ---- the sound page: one synth as modules and wires

// The name of the synth a block is, or nothing.
inline string App::synthOf(const Text& t) {
    std::istringstream in(plain(t.substr(0, t.find(U'\n'))));
    string word, name;
    in >> word >> name;
    return word == "synth" && t[0] == U's' && name[0] != '#' ? name : "";
}

inline std::vector<string> App::synthNames() const {
    std::vector<string> all;
    for (const Text& l : lines) {
        string name = l.empty() ? "" : synthOf(l);
        if (!name.empty() && std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name);
    }
    return all;
}

inline bool App::findSynth(const string& name, Block& b) const {
    for (int i = 0; i < int(lines.size()); i++)
        if (!lines[i].empty() && !name.empty() && synthOf(lines[i]) == name) return blockAt(i, b);
    return false;
}

// Shows a synth. When its code has a mistake, that is shown instead.
inline bool App::showSynth(const string& name) {
    Block b;
    if (!findSynth(name, b)) return false;
    try {
        Patch read = Patch::read(plainLines(blockText(b)));
        if (read.name != patch.name) { hits.clear(); selected.clear(); knobPage = 0; }
        patch = read;
        draft = {};
    } catch (const Mistake& m) {
        line = b.first;
        col = 0;
        lastEdit = 0;
        evaluate(blockText(b));
        follow = true;
        closeSound();
        return false;
    }
    if (!patch.find(selected)) { selected = patch.modules[0].id; knobPage = 0; }
    if (scanning) lookAtModule();
    return true;
}

// ---- sounds that are not made of modules yet

inline std::vector<App::SoundText> App::soundTexts(const Block& b) const {
    std::vector<SoundText> all;
    for (int i = b.first; i <= b.last; i++) {
        const string l = plain(lines[i]);
        const size_t end = Compiler::comment(l), from = l.find_first_not_of(' ');
        if (from == string::npos || from >= end) continue;
        const size_t colon = l.find(':');
        if (i == b.first) { if (colon < end) all.push_back({i, colon + 1, end}); continue; }
        if (l.compare(from, 6, "sound ") == 0) all.push_back({i, from + 6, end});
        const size_t inner = l.find(": sound ");
        if (inner < end) all.push_back({i, inner + 8, end});
    }
    return all;
}

inline std::vector<App::Word> App::soundWords(const string& l, size_t from, size_t to) {
    std::vector<Word> all;
    for (size_t i = from; i < to;) {
        if (!isalnum(static_cast<unsigned char>(l[i]))) { i++; continue; }
        Word w{i, i, "", ""};
        while (w.to < to && (isalnum(static_cast<unsigned char>(l[w.to])) || l[w.to] == '_')) w.to++;
        w.sound = l.substr(i, w.to - i);
        const bool number = w.sound.find_first_not_of("0123456789") == string::npos;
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

inline std::vector<App::Draft> App::draftsOf(const Block& b) const {
    std::vector<Draft> all;
    const string part = partOf(lines[b.first]);
    if (part.empty()) return all;
    Block own;
    for (const SoundText& s : soundTexts(b))
        for (const Word& w : soundWords(plain(lines[s.line]), s.from, s.to)) {
            bool there = !soundExists(w.sound) || findSynth(w.sound, own);
            for (const Draft& d : all) there = there || (d.sound == w.sound && d.n == w.n);
            if (!there) all.push_back({part, w.sound, w.n});
        }
    return all;
}

inline std::vector<App::Draft> App::drafts() const {
    std::vector<Draft> all;
    Block b{0, -1};
    for (int i = 0; i < int(lines.size()); i = std::max(b.last, i) + 1)
        if (!blank(lines[i]) && lines[i][0] != U' ' && blockAt(i, b) && b.first == i)
            for (const Draft& d : draftsOf(b)) all.push_back(d);
    return all;
}

inline bool App::findPart(const string& part, Block& b) const {
    for (int i = 0; i < int(lines.size()); i++)
        if (!part.empty() && !lines[i].empty() && lines[i][0] != U' ' && partOf(lines[i]) == part) return blockAt(i, b);
    return false;
}

// What a line under a part's name sets to one plain number, or nothing.
inline bool App::plainSetting(int i, size_t indent, string& control, double& number) const {
    const string l = plain(lines[i]).substr(0, Compiler::comment(plain(lines[i])));
    std::istringstream in(l);
    string word, value, more;
    in >> word >> value >> more;
    const Atom a(value.empty() ? "?" : value);
    auto known = CONTROLS.find(word);
    if (l.find_first_not_of(' ') != indent || !more.empty() || !a.numeric || known == CONTROLS.end()) return false;
    control = known->second.name;
    number = a.number;
    return true;
}

// Filters and spaces that a part sets go into its sound, to be turned there.
inline std::vector<int> App::movedLines(const Block& b, std::map<string, double>& values) const {
    static const std::set<string> WHAT = {"cutoff", "resonance", "hcutoff", "room", "size", "delay", "delaytime", "delayfeedback"};
    std::map<string, std::vector<int>> at;
    std::set<string> twice;
    const size_t indent = indentOf(b);
    for (int i = b.first + 1; i <= b.last; i++) {
        string control;
        double v;
        std::istringstream in(plain(lines[i]));
        string word;
        in >> word;
        auto any = CONTROLS.find(word);
        if (any == CONTROLS.end() || !WHAT.count(any->second.name)) continue;
        if (plainSetting(i, indent, control, v) && !at.count(control)) { at[control].push_back(i); values[control] = v; }
        else twice.insert(any->second.name);        // set in some other way too, so it stays
    }
    auto needs = [&](const char* first, std::initializer_list<const char*> with) {
        bool fine = at.count(first) && !twice.count(first);
        for (const char* w : with) fine = fine && !twice.count(w);
        for (const Kind& k : kinds()) for (const Dial& d : k.dials)
            if (!k.ready && fine && !d.control.empty() && values.count(d.control) && (d.control == first || std::find_if(with.begin(), with.end(), [&](const char* w) { return d.control == w; }) != with.end()))
                fine = values[d.control] >= d.low && values[d.control] <= d.high;
        if (fine) return;
        values.erase(first);
        at.erase(first);
        for (const char* w : with) { values.erase(w); at.erase(w); }
    };
    needs("cutoff", {"resonance"});
    needs("hcutoff", {});
    needs("room", {"size"});
    needs("delay", {"delaytime", "delayfeedback"});
    std::vector<int> all;
    for (auto& a : at) all.insert(all.end(), a.second.begin(), a.second.end());
    std::sort(all.begin(), all.end());
    return all;
}

inline string App::freeName(string wanted) const {
    string name;
    for (char c : wanted) if (isalnum(static_cast<unsigned char>(c))) name += char(tolower(c));
    if (name.empty() || isdigit(static_cast<unsigned char>(name[0]))) name = "own" + name;
    name.resize(std::min<size_t>(name.size(), 17));
    std::set<string> taken;
    for (const string& s : synthNames()) taken.insert(s);
    for (const Draft& d : drafts()) taken.insert(d.sound);     // it would replace those samples
    if (!taken.count(name)) return name;
    for (int i = 2;; i++) if (!taken.count(name + std::to_string(i))) return name + std::to_string(i);
}

// Shows what a part plays as modules that sound the same.
inline bool App::showDraft(const Draft& d) {
    Block b;
    if (!findPart(d.part, b)) return false;
    for (int i = b.first + 1; i <= b.last; i++) {
        std::istringstream in(plain(lines[i]));
        string word;
        in >> word;
        if (word == "n" || word == "loopat" || word == "unit") {
            say(decode(d.part) + U" uses " + decode(word) + U", which modules can't do yet");
            return false;
        }
    }
    const bool synth = SYNTHS.count(d.sound);
    if (synth && !kindOf(d.sound)) { say(decode(d.sound) + U" can't be opened yet"); return false; }
    std::map<string, double> v;
    movedLines(b, v);
    auto set = [&](const char* word, const char* control) { return v.count(control) ? "    " + string(word) + " " + writeNumber(v[control]) : ""; };
    std::vector<string> code{"synth " + freeName(draftsOf(b).size() > 1 ? d.part + d.sound + d.n : d.part), (synth ? "  " : "  sample ") + d.sound + (synth ? " 1" : "")};
    if (!synth && !d.n.empty()) code.push_back("    n " + d.n);
    if (!synth) code.push_back("    level 1");
    if (synth && v.count("resonance"))                     // it goes to the synth itself too
        for (const Dial& dial : kindOf(d.sound)->dials) if (dial.control == "resonance") code.push_back(set("resonance", "resonance"));
    if (v.count("hcutoff")) { code.push_back("  hpf " + writeNumber(v["hcutoff"])); code.push_back("    res 0"); }
    if (v.count("cutoff")) {
        code.push_back("  lpf " + writeNumber(v["cutoff"]));
        code.push_back("    res " + writeNumber(v.count("resonance") ? v["resonance"] : 0));
        code.push_back("    slope soft");
    }
    if (v.count("room")) { code.push_back("  room " + writeNumber(v["room"])); code.push_back(set("size", "size")); }
    if (v.count("delay")) {
        code.push_back("  delay " + writeNumber(v["delay"]));
        code.push_back(set("time", "delaytime"));
        code.push_back(set("feedback", "delayfeedback"));
    }
    for (const char* l : {"  out .75", "    decay .005", "    sustain 1", "    release .005"}) code.push_back(l);
    try { patch = Patch::read(code); }
    catch (const Mistake& m) { say(decode(m.text)); return false; }
    draft = d;
    origin = {};
    hits.clear();
    selected = patch.modules[0].id;
    knobPage = 0;
    if (scanning) lookAtModule();
    return true;
}

// Writes it into the code above its part, which then plays it.
inline void App::keepDraft() {
    Block b;
    const Draft d = draft;
    draft = {};
    if (!findPart(d.part, b)) return;
    for (const SoundText& s : soundTexts(b)) {
        const std::vector<Word> words = soundWords(plain(lines[s.line]), s.from, s.to);
        for (size_t i = words.size(); i-- > 0;)
            if (words[i].sound == d.sound && words[i].n == d.n) lines[s.line].replace(words[i].from, words[i].to - words[i].from, decode(patch.name));
    }
    std::map<string, double> values;
    const std::vector<int> moved = movedLines(b, values);
    for (size_t i = moved.size(); i-- > 0;) {
        lines.erase(lines.begin() + moved[i]);
        if (line >= moved[i] && line > 0) line--;
    }
    lines.insert(lines.begin() + b.first, 2, Text());
    lines[b.first] = U"synth " + decode(patch.name);
    if (line >= b.first) line += 2;
    col = std::clamp(col, 0, int(lines[line].size()));
    origin = d;
    if (playing.count(d.part)) alsoRun = d.part;
    say(U"now yours: synth " + decode(patch.name) + U", played by " + decode(d.part));
}

// Says so when a part has its own idea of a knob that is being turned.
inline void App::warnOfPart(const Dial& d) {
    if (d.control.empty() || !draft.part.empty()) return;
    Block b{0, -1};
    for (int i = 0; i < int(lines.size()); i = std::max(b.last, i) + 1) {
        if (blank(lines[i]) || lines[i][0] == U' ' || !blockAt(i, b) || b.first != i) continue;
        bool plays = false;
        for (const SoundText& s : soundTexts(b)) for (const Word& w : soundWords(plain(lines[s.line]), s.from, s.to)) plays = plays || w.sound == patch.name;
        for (int k = b.first + 1; plays && k <= b.last; k++) {
            std::istringstream in(plain(lines[k]));
            string word;
            in >> word;
            auto known = CONTROLS.find(word);
            if (known != CONTROLS.end() && known->second.name == d.control) {
                say(U"the part " + decode(partOf(lines[b.first])) + U" has its own " + decode(word) + U", that one counts");
                return;
            }
        }
    }
}

// Opens the synth at the cursor, or the one that the part there plays.
inline void App::openSound() {
    wantSound = false;
    if (dirtyKnob) runKnob();
    page = SOUND_PAGE;
    picking = 0;
    hintUntil = 0;
    Block b;
    string name;
    std::vector<Draft> here;
    if (blockAt(line, b)) {
        name = synthOf(lines[b.first]);
        if (name.empty())
            try {
                here = draftsOf(b);
                Block own;
                for (const string& s : Compiler::compile(plainLines(blockText(b))).sounds) if (findSynth(s, own)) { name = s; break; }
            } catch (const Mistake&) {}
    }
    if (name.empty() && !here.empty() && showDraft(here[0])) return;
    std::vector<string> all = synthNames();
    if (name.empty() && std::find(all.begin(), all.end(), patch.name) != all.end()) name = patch.name;
    if (name.empty() && !all.empty()) name = all[0];
    if (!name.empty()) { showSynth(name); return; }
    patch = Patch{};
    draft = {};
    for (const Draft& d : drafts()) if (showDraft(d)) break;
    if (scanning) lookAtModule();
}

inline void App::closeSound() {
    if (page != SOUND_PAGE) return;
    if (dirtyKnob) runKnob();
    page = CODE_PAGE;
    dragFrom.clear();
    dragSlot = -1;
    Block b, here;                         // the cursor goes to the synth, unless a part that plays it is there
    if (findSynth(patch.name, b) && blockAt(line, here) && !synthOf(lines[here.first]).empty() && here.first != b.first) { line = b.first; col = 0; }
    follow = true;
    screen.uncover();
}

// Puts the synth back into the code.
inline void App::writeSynth() {
    if (!draft.part.empty()) keepDraft();
    Block b;
    if (!findSynth(patch.name, b)) return;
    std::vector<Text> code;
    for (const string& s : patch.write()) code.push_back(decode(s));
    lines.erase(lines.begin() + b.first, lines.begin() + b.last + 1);
    lines.insert(lines.begin() + b.first, code.begin(), code.end());
    if (line > b.last) line += int(code.size()) - (b.last - b.first + 1);
    else if (line > b.first) line = std::min(line, b.first + int(code.size()) - 1);
    col = std::clamp(col, 0, int(lines[line].size()));
    changed = now();
    dirtyKnob = true;
}

inline void App::runSynth() {
    Block b;
    if (findSynth(patch.name, b)) takePlaces(b.first, b.last);
    if (started && findSynth(patch.name, b)) evaluate(blockText(b));
    if (!alsoRun.empty() && findPart(alsoRun, b)) evaluate(blockText(b));
    alsoRun.clear();
}

inline void App::newSynth() {
    static const char* NAMES[] = {"hauler", "beacon", "orbit", "reactor", "airlock", "signal", "colony", "derelict", "cryo", "ion", "probe", "vapour"};
    std::vector<string> all = synthNames();
    string name;
    for (int i = 0; name.empty(); i++) {
        string n = NAMES[i % 12] + (i < 12 ? "" : std::to_string(i / 12 + 1));
        if (std::find(all.begin(), all.end(), n) == all.end()) name = n;
    }
    remember('x');
    int at = 0;                            // after the other synths, or the tempo
    Block b;
    if (!all.empty() && findSynth(all.back(), b)) at = b.last + 1;
    else for (int i = 0; i < int(lines.size()) && !at; i++) if (lines[i].compare(0, 6, U"tempo ") == 0) at = i + 1;
    std::vector<Text> code;
    if (at) code.push_back(U"");
    code.push_back(U"synth " + decode(name));
    for (const char32_t* t : {U"  saw .8", U"  lpf 700 follow env .4", U"    res .2", U"  env", U"    decay .3", U"  out .8"}) code.push_back(t);
    if (at >= int(lines.size()) || !blank(lines[at])) code.push_back(U"");
    lines.insert(lines.begin() + at, code.begin(), code.end());
    if (line >= at) line += int(code.size());
    showSynth(name);
    runSynth();
    strike();
    say(U"use it in a part: sound " + decode(name));
}

inline void App::strike(double key) {
    loudAt = std::max(loudAt, now() - 1);      // look at the wave often from now on
    if (!started) { say(U"the sound is still starting"); return; }
    if (patch.name.empty()) return;
    bool sampled = false;                  // samples sound as recorded at middle c
    for (const Module& m : patch.modules) sampled = sampled || m.kind->word == "sample";
    Patch heard = patch;
    if (!draft.part.empty()) heard.name = "preview0";      // not known by its name yet
    player.synth(measured(heard));
    for (const Module& m : patch.modules) if (m.kind->ready && m.dials.size() > 2 && m.kind->dials.back().word != "tune") sampled = true;
    player.strike(heard.name, key >= 0 ? key : sampled ? 60 : 48, 0.4);
}

inline bool App::quiet() const {
    for (const Hit& h : hits) if (h.start + h.length > now() - 1) return false;
    return true;
}

inline Live App::live() const {
    Live l;
    for (const Hit& h : hits)
        if (h.start <= drawn && drawn - h.start < l.age) l = {drawn - h.start, h.length, h.cycle + (drawn - h.start) * h.speed, h.speed};
    return l;
}

inline void App::removeModule() {
    const Module* m = patch.find(selected);
    if (!m || picking) return;
    int sources = 0;
    for (const Module& other : patch.modules) sources += other.is(Kind::SOURCE);
    if (m->is(Kind::OUT)) { say(U"a sound always has an out"); return; }
    if (m->is(Kind::SOURCE) && sources == 1) { say(U"a sound needs something to start from"); return; }
    remember('x');
    size_t at = size_t(m - &patch.modules[0]);
    patch.remove(selected);
    selected = patch.modules[std::min(at, patch.modules.size() - 1)].id;
    knobPage = 0;
    changePatch();
}

// Joins two modules with a wire, or cuts the one between them.
inline void App::join(const string& from, const string& to, int dial) {
    const Module *a = patch.find(from), *b = patch.find(to);
    if (!a || !b || a == b) return;
    if (b->is(Kind::MOVER) && !a->is(Kind::MOVER)) std::swap(a, b);
    const string source = a->id, target = b->id;
    if (a->is(Kind::MOVER)) {
        const size_t d = dial < 0 ? Patch::mainDial(*b) : size_t(dial);
        if (!Patch::canFollow(*b, d)) { say(decode(dial < 0 ? target : b->kind->dials[d].word) + U" can't follow anything"); return; }
        std::vector<Follow>& follows = patch.find(target)->dials[d].follows;
        auto old = std::find_if(follows.begin(), follows.end(), [&](const Follow& f) { return f.mover == source; });
        if (old == follows.end() && follows.size() >= 3) { say(U"a knob can follow 3 movers"); return; }
        remember('x');
        if (old != follows.end()) { follows.erase(old); say(U"cut"); }
        else { patch.follow(source, target, d); say(U"joined. drag it there again to cut it"); }
    } else if (a->is(Kind::SOURCE) && (b->is(Kind::EFFECT) || b->is(Kind::OUT))) {
        remember('x');
        patch.find(source)->into.clear();
        if (patch.goesInto(*a) != target) patch.find(source)->into = target;
    } else if (a->is(Kind::EFFECT) && b->is(Kind::EFFECT)) {
        remember('x');
        const Kind* kind = a->kind;
        size_t place = size_t(b - &patch.modules[0]);
        patch.moveBefore(source, target);
        selected = patch.modules[place].kind == kind ? patch.modules[place].id : target;
        knobPage = 0;
        changePatch();
        return;
    } else { say(U"these two can't be joined"); return; }
    if (selected != target) knobPage = 0;
    selected = target;
    changePatch();
}

// ---- its knobs

inline std::vector<App::Slot> App::slots() const {
    std::vector<Slot> all;
    if (const Module* m = patch.find(selected))
        for (size_t i = 0; i < m->dials.size(); i++) {
            all.push_back({i, -1});
            for (size_t f = 0; f < m->dials[i].follows.size(); f++) all.push_back({i, int(f)});
        }
    return all;
}

// The knob at a place on the screen, or -1.
inline int App::slotAt(int row, int column) const {
    if (row <= knobTop() || row >= (pianoOn() ? knobTop() + 5 : buttonTop())) return -1;
    int k = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0) + knobPage * perPage();
    return k < int(slots().size()) ? k : -1;
}

inline const std::vector<string>& App::sampleNames() {
    static const std::vector<string> all = [] {
        std::vector<string> names;
        DIR* dir = opendir((string(getenv("HOME")) + "/.local/share/SuperCollider/downloaded-quarks/Dirt-Samples").c_str());
        while (dirent* e = dir ? readdir(dir) : nullptr)
            if (e->d_type == DT_DIR && e->d_name[0] != '.' && string(e->d_name).find(' ') == string::npos) names.push_back(e->d_name);
        if (dir) closedir(dir);
        std::sort(names.begin(), names.end());
        return names;
    }();
    return all;
}

inline double App::slotAmount(const Slot& s) const {
    const Module& m = *patch.find(selected);
    const Dial& d = m.kind->dials[s.dial];
    const Position& p = m.dials[s.dial];
    if (s.follow >= 0) return (p.follows[size_t(s.follow)].amount + 1) / 2;
    if (d.curve != Dial::CHOICE) return d.toAmount(p.value);
    const auto& all = choicesOf(d);
    size_t at = size_t(std::find(all.begin(), all.end(), p.choice) - all.begin());
    return all.size() < 2 || at == all.size() ? 0 : double(at) / double(all.size() - 1);
}

inline void App::turnSlot(const Slot& s, double amount) {
    Module& m = *patch.find(selected);
    const Dial& d = m.kind->dials[s.dial];
    Position& p = m.dials[s.dial];
    const string before = joinLines(patch.write());
    amount = std::clamp(amount, 0.0, 1.0);
    if (s.follow >= 0) p.follows[size_t(s.follow)].amount = std::round((amount * 2 - 1) * 50) / 50;
    else if (d.curve == Dial::CHOICE) {
        const auto& all = choicesOf(d);
        if (all.empty()) return;
        p.choice = all[size_t(std::lround(amount * double(all.size() - 1)))];
    } else {
        double v = d.toValue(amount);
        if (d.word == "lfo") v = std::pow(2, std::round(std::log2(v)));     // in step with the bars
        if (d.curve == Dial::LINEAR) v = std::round(v * 100) / 100;
        if (v >= 1000) v = std::round(v / 10) * 10;
        p.value = std::clamp(atof(writeNumber(v).c_str()), d.low, d.high);
    }
    if (joinLines(patch.write()) != before) writeSynth();
}

inline string App::joinLines(const std::vector<string>& all) {
    string s;
    for (const string& l : all) s += l + "\n";
    return s;
}

// ---- touching it

inline void App::soundFinger(int row, int column) {
    if (finger.down && finger.fresh) {
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        dragSlot = -1;
        dragFrom.clear();
        if (patch.name.empty()) return;
        pianoKey = pianoOn() ? pianoAt(finger.x, finger.y) : -1;
        if (pianoKey >= 0) { strike(pianoKey); return; }
        if (row >= BOARD && row < nameRow() && !picking) {
            dragFrom = schematic.at(boardX(), boardY());
            if (dragFrom == "+") dragFrom.clear();
        }
        dragSlot = slotAt(row, column);
        if (dragSlot >= 0) dragAmount = slotAmount(slots()[size_t(dragSlot)]);
    } else if (pianoKey >= 0) {                // from key to key
        const int key = finger.down ? pianoAt(finger.x, finger.y) : -1;
        if (key >= 0 && key != pianoKey) strike(key);
        if (key >= 0 || !finger.down) pianoKey = key;
        if (!finger.down) finger.ours = false;
    } else if (finger.down && finger.ours) {
        if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14 && !finger.moved) {
            finger.moved = true;
            if (dragSlot >= 0) {
                lastEdit = 0;
                remember('k');
                const Slot s = slots()[size_t(dragSlot)];
                if (s.follow < 0) warnOfPart(patch.find(selected)->kind->dials[s.dial]);
            }
        }
        if (finger.moved && dragSlot >= 0) turnSlot(slots()[size_t(dragSlot)], dragAmount + (finger.x - finger.x0) / 400.0);
    } else if (!finger.down && finger.ours) {
        finger.ours = false;
        const string from = dragFrom;
        const int slot = dragSlot;
        dragFrom.clear();
        dragSlot = -1;
        if (!finger.moved) { soundTap(row, column, slot); return; }
        if (slot >= 0) {
            if (dirtyKnob) runKnob();
            if (quiet()) strike();
        } else if (!from.empty()) {
            int over = slotAt(row, column);
            const Module* m = patch.find(from);
            if (over >= 0 && m->is(Kind::MOVER)) join(from, selected, int(slots()[size_t(over)].dial));
            else if (row >= BOARD && row < nameRow()) join(from, schematic.at(boardX(), boardY()));
        }
    }
}

inline void App::soundTap(int row, int column, int slot) {
    if (row >= BOARD && row < nameRow()) {
        if (patch.name.empty()) { newSynth(); return; }
        if (picking) {
            const std::vector<const Kind*> all = choices();
            const int k = choiceAt(boardX(), boardY());
            const bool more = picking == 1 && k == int(all.size());
            picking = more ? 2 : 0;
            if (k >= 0 && k < int(all.size())) addModule(all[size_t(k)]->word);
            return;
        }
        string id = schematic.at(boardX(), boardY());
        if (id == "+") {
            if (patch.modules.size() >= Patch::MOST) say(U"a sound has at most 16 modules");
            else picking = 1;
        } else if (id == selected && patch.find(id)->kind->word == "sample") turnPage(2);
        else if (!id.empty()) { selected = id; knobPage = 0; }
    } else if (row >= nameRow() && row < knobTop()) {
        for (const Name& n : names())
            if ((row >= nameRow() + 2) == (n.row > 0) && column >= n.from - 1 && column <= n.from + int(n.text.size())) {
                if (!n.draft.part.empty()) showDraft(n.draft);
                else if (n.synth.empty()) newSynth();
                else showSynth(n.synth);
                picking = 0;
                return;
            }
    } else if ((row == knobTop() || row == knobTop() + 1) && column >= screen.cols - LEFT - 5 && !patch.name.empty()) {
        settings["piano"] = pianoOn() ? "off" : "on";
        saveSettings();
        knobPage = 0;
        screen.uncover(1);
    } else if (row == knobTop() && int(slots().size()) > perPage()) knobPage = (knobPage + 1) % ((int(slots().size()) + perPage() - 1) / perPage());
    else if (slot >= 0) {                  // a tap goes one step through a list
        const Slot s = slots()[size_t(slot)];
        const Dial& d = patch.find(selected)->kind->dials[s.dial];
        if (s.follow >= 0 || (d.curve != Dial::CHOICE && d.curve != Dial::WHOLE)) return;
        const double steps = d.curve == Dial::CHOICE ? double(choicesOf(d).size()) - 1 : d.high - d.low;
        if (steps < 1) return;
        lastEdit = 0;
        remember('k');
        turnSlot(s, slotAmount(s) + ((column - LEFT) % 14 < 6 ? -1 : 1) / steps);
        if (dirtyKnob) runKnob();
        if (quiet()) strike();
    }
}

// ---- adding a module

inline std::vector<const Kind*> App::choices() const {
    std::vector<const Kind*> all;
    for (const Kind& k : kinds()) if (k.role != Kind::OUT && k.ready == (picking == 2)) all.push_back(&k);
    return all;
}

inline int App::choiceAt(int x, int y) const {
    int column = (x - PICK_X) / PICK_STEP_X, row = (y - PICK_Y) / pickStep(), k = row * 3 + column;
    return x < PICK_X || y < PICK_Y || column > 2 || k >= int(choices().size()) + (picking == 1) ? -1 : k;
}

inline void App::addModule(const string& word) {
    if (kindOf(word)->role == Kind::SPACE && patch.find(word)) { say(U"there is one " + decode(word) + U" in a sound"); return; }
    remember('x');
    selected = patch.add(word);
    knobPage = 0;
    changePatch();
    if (kindOf(word)->role == Kind::MOVER) say(U"now drag it onto what it should move");
}

// ---- drawing it

// The synths to choose from, as far as they fit, and "+ new".
inline std::vector<App::Name> App::names() const {
    std::vector<Name> all;
    std::vector<string> known = synthNames();
    std::vector<Draft> parts(known.size());
    size_t first = 0;
    size_t here = size_t(std::find(known.begin(), known.end(), patch.name) - known.begin());
    std::map<string, int> sounds;
    const std::vector<Draft> open = drafts();
    for (const Draft& d : open) sounds[d.part]++;
    for (const Draft& d : open) {
        if (d.part == draft.part && d.sound == draft.sound && d.n == draft.n) here = known.size();
        known.push_back(sounds[d.part] > 1 ? d.sound + (d.n.empty() ? "" : ":" + d.n) : d.part);
        parts.push_back(d);
    }
    // Two rows of them, with the one after this in sight to go on from there.
    const size_t next = std::min(here + 1, known.empty() ? 0 : known.size() - 1);
    for (bool seen = known.empty(); ; first++) {
        all.clear();
        int at = LEFT, row = 0;
        for (size_t i = first; i < known.size(); i++) {
            const int size = int(known[i].size());
            if (at + size > screen.cols - LEFT - (row ? 0 : 8)) { at = LEFT; if (++row > 1) break; }
            all.push_back({parts[i].part.empty() ? known[i] : "", decode(known[i]), at, row * 2, parts[i]});
            at += size + 3;
            seen = seen || i == next;
        }
        if (seen || first >= next) break;
    }
    all.push_back({"", U"+ new", screen.cols - LEFT - 5, 0, {}});
    return all;
}

inline void App::drawSound() {
    if (!board.width) board.resize(screen.cols * screen.cw, BOARD_ROWS * screen.ch);
    const Live l = live();
    auto write = [this](Canvas& c, int x, int y, const string& s, Colour colour, bool bold) { screen.text(c, x, y, decode(s), colour, bold); };
    if (patch.name.empty()) {
        board.fill(0, 0, board.width, board.height, BACK);
        write(board, board.width / 2 - 17 * 7, board.height / 2 - 28, "no sounds yet", AMBER, true);
        write(board, board.width / 2 - 17 * 7, board.height / 2 + 14, "tap to build one", DIM, false);
    } else if (picking) drawChoices();
    else {
        schematic.arrange(patch, board.width, board.height);
        auto small = [this](Canvas& c, int x, int y, const string& s, uint32_t colour, bool bold) { screen.small(c, x, y, s, colour, bold); };
        schematic.draw(board, patch, selected, l, drawn, write, small, [this](double hz) { return heardAround(hz); });
        drawScope();
        const Schematic::Box* b = schematic.find(dragFrom);
        if (b && finger.moved) {
            const Colour colour = patch.find(dragFrom)->is(Kind::MOVER) ? ORANGE : BRIGHT;
            const Schematic::Box* over = schematic.find(schematic.at(boardX(), boardY()));
            if (over && over->id != "+" && over->id != b->id) board.frame(over->x - 6, over->y - 6, over->w + 12, over->h + 12, 3, PALETTE[colour]);
            board.line(b->x + b->w / 2, b->y + b->h / 2, boardX(), boardY(), 4, PALETTE[colour]);
            board.fill(boardX() - 9, boardY() - 9, 18, 18, PALETTE[colour]);
        }
    }
    screen.cover(board, BOARD);

    drawNames();
    drawSlots(l);
    if (pianoOn() && !patch.name.empty()) drawPiano();
    else screen.uncover(1);
}

// The sound that comes out, where the modules leave room for it.
inline void App::drawScope() {
    const Schematic::Box& b = schematic.scope;
    if (!b.w) return;
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { board.fill(x, y, w, h, c); };
    fill(b.x, b.y, b.w, b.h, BACK);
    board.corners(b.x, b.y, b.w, b.h, 16, 2, PALETTE[DIM]);
    const int x = b.x + 12, w = b.w - 24, middle = b.y + b.h / 2 + 8;
    fill(x, middle, w, 1, FAINT);
    for (int i = 0; i <= 10; i++) fill(x + i * (w - 1) / 10, middle - 3, 1, 7, PALETTE[DIM]);
    const bool loud = trace(fill, x, middle, w, b.h / 2 - 26, 2, PALETTE[BRIGHT]);
    char level[16];
    snprintf(level, sizeof level, "%.0f DB", 20 * std::log10(std::max(peak, 1e-4)));
    const string right = loud ? level : "SILENT";
    screen.small(board, x, b.y + 8, "OUT", PALETTE[DIM], false);
    screen.small(board, x + w - 8 * int(right.size()), b.y + 8, right, PALETTE[loud ? AMBER : DIM], false);
}

inline void App::drawNames() {
    if (now() < hintUntil) screen.text(LEFT, nameRow(), hint.substr(0, size_t(screen.cols - 2 * LEFT)), BRIGHT);
    else for (const Name& n : names()) {
        const bool part = !n.draft.part.empty();
        const bool here = part ? n.draft.part == draft.part && n.draft.sound == draft.sound && n.draft.n == draft.n
                               : draft.part.empty() && !n.synth.empty() && n.synth == patch.name;
        screen.text(n.from, nameRow() + n.row, n.text, here ? BRIGHT : n.synth.empty() && !part ? AMBER : DIM, here);
    }
}

inline void App::drawChoices() {
    board.fill(0, 0, board.width, board.height, BACK);
    screen.text(board, PICK_X, 18, picking == 2 ? U"add a synth of superdirt" : U"add a module", BRIGHT, true);
    int i = 0;
    for (const Kind* k : choices()) {
        int x = PICK_X + i % 3 * PICK_STEP_X, y = PICK_Y + i / 3 * pickStep(), h = pickHeight();
        i++;
        const bool gone = k->role == Kind::SPACE && patch.find(k->word);
        const Colour colour = gone ? DIM : k->role == Kind::MOVER ? ORANGE : AMBER;
        board.frame(x, y, PICK_W, h, 1, k->role == Kind::MOVER ? EMBER : FAINT);
        board.corners(x, y, PICK_W, h, 14, 3, PALETTE[colour]);
        const string label = picking == 2 && k->word.size() > 14 ? k->word.substr(0, 14) : k->word;
        screen.text(board, x + 14, y + (picking == 2 ? 11 : 12), decode(label), colour, true);
        if (picking == 2) continue;
        const char32_t* role = k->role == Kind::SOURCE ? U"makes sound" : k->role == Kind::MOVER ? U"moves knobs" : k->role == Kind::SPACE ? U"space" : U"shapes sound";
        screen.text(board, x + 14, y + 50, role, DIM);
    }
    if (picking == 1) {
        const int x = PICK_X + i % 3 * PICK_STEP_X, y = PICK_Y + i / 3 * pickStep();
        board.corners(x, y, PICK_W, pickHeight(), 14, 3, PALETTE[BRIGHT]);
        screen.text(board, x + 14, y + 12, U"superdirt", BRIGHT, true);
        screen.text(board, x + 14, y + 50, U"ready synths >", DIM);
    }
}

inline void App::drawSlots(const Live& l) {
    const int top = knobTop();
    const Module* m = patch.find(selected);
    int from = LEFT;
    const std::vector<Slot> all = slots();
    if (m) {
        screen.text(LEFT, top, decode(m->id), m->is(Kind::MOVER) ? ORANGE : BRIGHT, true);
        from += int(m->id.size()) + 1;
    }
    int end = screen.cols - LEFT;
    const size_t per = size_t(perPage());
    if (m) {
        screen.text(end - 4, top, U"keys", pianoOn() ? BRIGHT : DIM, pianoOn());
        end -= 5;
    }
    if (all.size() > per) {
        Text more = decode(std::to_string(knobPage + 1) + "/" + std::to_string((all.size() + per - 1) / per));
        screen.text(end - int(more.size()), top, more, BRIGHT);
        end -= int(more.size()) + 1;
    }
    if (m && all.size() <= per) {
        const string label = Schematic::label(patch, m->id);
        auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
        auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
        plate(fill, small, screen.ox + end * screen.cw - plateWidth(label), screen.oy + top * screen.ch + 5, label, PALETTE[m->is(Kind::MOVER) ? ORANGE : DIM]);
        end -= (plateWidth(label) + 8) / screen.cw + 1;
    }
    drawSoundLine(from, end);
    for (size_t i = size_t(knobPage) * per; m && i < all.size() && i < size_t(knobPage + 1) * per; i++) {
        const Dial& d = m->kind->dials[all[i].dial];
        const Position& p = m->dials[all[i].dial];
        const int at = int(i % per), c = LEFT + at % 4 * 14, r = top + 2 + at / 4 * 3;
        const bool wire = all[i].follow >= 0;
        if (d.curve == Dial::CHOICE) {
            screen.text(c, r, decode(d.word), AMBER);
            screen.text(c, r + 1, decode(p.choice).substr(0, size_t(BAR)), BRIGHT);
            continue;
        }
        const Text value = decode(writeNumber(wire ? p.follows[size_t(all[i].follow)].amount : p.value));
        Text label = wire ? U"~" + decode(p.follows[size_t(all[i].follow)].mover) : decode(d.word);
        label.resize(std::min(label.size(), size_t(BAR) - 1 - std::min(value.size(), size_t(5))));
        screen.text(c, r, label, wire ? ORANGE : AMBER);
        screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
        const double amount = slotAmount(all[i]);
        const bool middle = wire || d.low < 0;                             // the bar starts in the middle
        const bool moved = !wire && !p.follows.empty();
        drawDial(c, r, amount, middle, wire ? ORANGE : AMBER, wire ? "-1" : shortNumber(d.low), "", wire ? "1" : shortNumber(d.high),
                 moved ? Schematic::standing(patch, *m, all[i].dial, l) : -1);
    }
}

// ---- the keys under it

// The note at a place on the screen, or -1.
inline int App::pianoAt(int x, int y) const {
    if (y < PIANO - 10 || y >= PIANO + 70 || x < 29 || x >= 771) return -1;
    static const int notes[] = {0, 2, 4, 5, 7, 9, 11};
    const double at = (x - 29) / 26.5;
    if (y < PIANO + 34) {                      // the black ones are in front
        const int left = int(std::floor(at + .5)) - 1;       // the white one before the closest gap
        if (left >= 0 && left < WHITE - 1 && std::fabs(at - left - 1) < .42 && left % 7 != 2 && left % 7 != 6) return pianoFrom + left / 7 * 12 + notes[left % 7] + 1;
    }
    const int white = std::clamp(int(at), 0, WHITE - 1);
    return pianoFrom + white / 7 * 12 + notes[white % 7];
}

inline void App::drawPiano() {
    static const int notes[] = {0, 2, 4, 5, 7, 9, 11};
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (!piano.width) piano.resize(screen.cols * screen.cw, 3 * screen.ch);
    std::set<int> lit;
    const int last = pianoFrom + WHITE / 7 * 12;
    for (const Hit& h : hits) {
        if (h.start > drawn || drawn > h.start + std::max(h.length, .12)) continue;
        for (double k : h.keys) {
            const int key = int(std::lround(k));
            lit.insert(key);
            // The keys go to where the notes are
            if ((key >= pianoFrom && key < last) || drawn - pianoMoved < 2) continue;
            pianoFrom = std::clamp(key < pianoFrom ? int(std::floor(key / 12.)) * 12 : int(std::floor(key / 12.)) * 12 - 36, 0, 84);
            pianoMoved = drawn;
        }
    }
    if (pianoKey >= 0) lit.insert(pianoKey);
    const int left = 29 - screen.ox, top = PIANO - screen.oy - pianoRow() * screen.ch;
    piano.fill(0, 0, piano.width, piano.height, BACK);
    auto place = [&](int white) { return left + int(std::lround(white * 26.5)); };
    for (int i = 0; i < WHITE; i++) {
        const int key = pianoFrom + i / 7 * 12 + notes[i % 7], x = place(i), w = place(i + 1) - x - 3;
        const bool on = lit.count(key);
        piano.fill(x, top, w, 56, on ? PALETTE[BRIGHT] : 0x1C1200);
        piano.fill(x, top + 55, w, 2, PALETTE[on ? AMBER : DIM]);
        if (on || i % 7 == 0) screen.small(piano, x + 4, top + 37, names[key % 12] + std::to_string(key / 12 - 1), on ? BACK : PALETTE[DIM], on);
    }
    for (int i = 0; i < WHITE - 1; i++) {
        if (i % 7 == 2 || i % 7 == 6) continue;
        const int key = pianoFrom + i / 7 * 12 + notes[i % 7] + 1, x = place(i + 1) - 9;
        const bool on = lit.count(key);
        piano.fill(x - 1, top, 17, 33, BACK);
        piano.fill(x, top, 15, 32, on ? PALETTE[BRIGHT] : FAINT);
    }
    screen.cover(piano, pianoRow(), 1);
}
