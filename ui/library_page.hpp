// The library page: beats, melodies and sounds, heard in the piece before they
// are taken. What it does is plain code in the piece. Enter keeps it, Escape
// brings back what was there. See patterns.hpp for what is in it.

#pragma once

#include "app.hpp"

// ---- the scale of the piece

// Every part without its own is read with it.
inline void App::findHome() {
    string& home = Compiler::home();
    home.clear();
    auto was = known.find("scale");
    for (const Text& l : lines) {
        if (l.compare(0, 6, U"scale ") != 0) continue;
        try { home = Compiler::compile({was == known.end() ? plain(l) : plain(was->second.substr(0, was->second.find(U'\n')))}).scale; } catch (const Mistake&) {}
        return;
    }
    if (was != known.end()) known.erase(was);
}

// ---- what is in it

inline string App::keptFolder(int kind) const { return shelf.folder + "/library/" + (kind == Idea::BEAT ? "beats" : kind == Idea::MELODY ? "melodies" : "sounds"); }

inline void App::listKept() {
    kept.clear();
    for (int kind = 0; kind < 3; kind++) {
        std::vector<string> names = Shelf::names(keptFolder(kind));
        std::sort(names.begin(), names.end());
        for (const string& n : names) if (Shelf::named(n)) kept.push_back({Idea::Kind(kind), YOURS, n, Shelf::read(keptFolder(kind) + "/" + n + ".slop")});
    }
}

inline std::vector<string> App::families() const {
    std::vector<string> all;
    for (const Idea& i : ideas()) if (i.kind == shelfKind && std::find(all.begin(), all.end(), i.family) == all.end()) all.push_back(i.family);
    all.push_back(YOURS);
    return all;
}

inline std::vector<const Idea*> App::shown() const {
    std::vector<const Idea*> all;
    for (const Idea& i : family == YOURS ? kept : ideas()) if (i.kind == shelfKind && i.family == family) all.push_back(&i);
    return all;
}

inline const std::vector<Dot>& App::pictureOf(const Idea& i) {
    auto it = pictures.find(i.code);
    if (it != pictures.end()) return it->second;
    if (pictures.size() > 400) pictures.clear();
    std::vector<Dot> dots;
    const std::vector<std::vector<Text>> parts = partsOf(i.code);
    const string home = Compiler::home();
    Compiler::home().clear();
    if (i.kind == Idea::MELODY) {
        std::vector<Text> part = parts[0];
        part.insert(part.begin() + 1, Text(::indentOf(part), U' ') + U"sound x");
        part.insert(part.begin() + 1, Text(::indentOf(part), U' ') + U"scale a3 minor");
        dots = dotsOf(part, 4);
    } else if (i.kind == Idea::BEAT)
        for (size_t p = 0; p < parts.size(); p++)
            for (Dot d : dotsOf(parts[p], 2)) { d.key = parts.size() < 2 ? .5 : double(p) / double(parts.size() - 1); dots.push_back(d); }
    Compiler::home() = home;
    return pictures[i.code] = dots;
}

// ---- opening it

// Which family a part is of, by its name.
inline string App::familyOf(const string& part) const {
    static const std::vector<std::pair<string, string>> ALL = {
        {"kick", "kick"}, {"bd", "kick"}, {"clap", "clap"}, {"snare", "clap"}, {"hat", "hats"}, {"open", "hats"}, {"ride", "hats"}, {"perc", "perc"}, {"tom", "perc"},
        {"bass", "bass"}, {"sub", "bass"}, {"arp", "arps"}, {"chord", "chords"}, {"stab", "chords"}, {"pad", "chords"}, {"lead", "leads"}, {"tune", "leads"}, {"melody", "leads"}};
    for (auto& a : ALL) if (part.compare(0, a.first.size(), a.first) == 0) return a.second;
    return "";
}

inline std::vector<Text> App::partCode(const string& part) const {
    const Shape::Unit* u = shape().find(Shape::PART, part);
    return u ? codeOf(*u) : std::vector<Text>();
}

// At the kind of thing the cursor is on.
inline void App::openLibrary() {
    if (page == LIBRARY_PAGE) return;
    if (page != CODE_PAGE) turnPage(0);
    const Shape::Unit* u = unitAt(line);
    if (u && u->kind == Shape::SOUND) {
        shelfKind = Idea::SOUND;
        if (!u->users.empty()) target = u->users[0];
    } else if (u && u->kind == Shape::PART) {
        target = u->name;
        shelfKind = isMelody(codeOf(*u)) ? Idea::MELODY : Idea::BEAT;
    }
    if (!shape().find(Shape::PART, target)) target.clear();
    page = LIBRARY_PAGE;
    byHand = false;
    listKept();
    showKind(shelfKind);
    menu.items.clear();
    grip = {};
    hintUntil = 0;
    square = 0;
    screen.uncover();
}

inline void App::showKind(int kind) {
    shelfKind = kind;
    const std::vector<string> all = families();
    family = familyOf(target);
    if (kind == Idea::SOUND) family = family == "bass" ? "bass" : family == "chords" ? "pads" : "keys";
    if (std::find(all.begin(), all.end(), family) == all.end()) family = all[0];
    chosenIdea.clear();
    ideaPage = codeScroll = 0;
    renaming = false;
}

inline void App::leaveLibrary() {
    if (trial) takeTrial();
    renaming = false;
    page = CODE_PAGE;
    hintUntil = std::min(hintUntil, now() + 4);
    const Shape::Unit* u = shape().find(Shape::PART, target);
    const Shape::Unit* here = unitAt(line);
    if (u && !(here && (here == u || here->owner == int(u - shape().units.data())))) { line = u->first; col = 0; anchor.line = -1; }
    if (hidden(line, -1)) leaveScene();
    follow = true;
    screen.uncover();
}

// ---- trying: the piece is changed and heard, and can go back

inline void App::beginTrial() {
    if (trial) return;
    if (dirtyKnob) runKnob();
    save();
    const double unsaved = changed;
    settle();
    trial = std::make_unique<Trial>();
    trial->lines = lines;
    trial->line = line;
    trial->col = col;
    trial->known = known;
    trial->playing = playing;
    trial->state = playing.empty() ? Player::SILENT : player.state();
    remember('x');
    trial->changed = unsaved;
}

// Plays the parts as they are written now, in time with the rest.
inline void App::hear(const std::set<string>& parts) {
    if (!started) { say(U"you will hear it when the sound is ready"); return; }
    findHome();
    const bool still = playing.empty() || player.state() != Player::PLAYING;
    if (still) playPause();
    for (const string& part : parts) {
        Block b;
        trial->parts.insert(part);
        if (!findPart(part, b)) continue;
        for (const Shape::Unit* u : soundsOf(shape(), part)) {
            const Text sound = blockText({u->first, u->last});
            auto was = known.find("synth " + u->name);
            if (was == known.end() || was->second != sound) evaluate(sound);
        }
        auto was = known.find(part);
        const bool on = playing.count(part) && !playing[part];
        if (!on || was == known.end() || was->second != blockText(b)) evaluate(blockText(b));
    }
    hush();
}

inline void App::dropTrial() {
    if (!trial) return;
    const std::unique_ptr<Trial> t = std::move(trial);
    lines = t->lines;
    line = t->line;
    col = t->col;
    forget();
    lastEdit = 0;
    changed = t->changed;
    chosenIdea.clear();
    if (!started) return;
    for (const string& part : t->parts) {
        auto was = t->playing.find(part);
        auto code = t->known.find(part);
        if (was == t->playing.end() || code == t->known.end()) {
            if (playing.erase(part)) player.drop(part);
            known.erase(part);
            continue;
        }
        evaluate(code->second, true);
    }
    hush();
    if (t->state == Player::STOPPED || t->state == Player::SILENT) {
        stopAll();
        if (t->state == Player::SILENT) {
            for (auto& p : playing) player.drop(p.first);
            playing.clear();
            away.clear();
            scene.clear();
        }
    } else if (t->state == Player::PAUSED && player.state() == Player::PLAYING) playPause();
}

inline void App::takeTrial() {
    if (!trial) return;
    const std::unique_ptr<Trial> t = std::move(trial);
    changed = now();
    for (const string& part : t->parts) { away.erase(part); writeWord(part, U"mute", false); }       // it was heard, and still is
    hush();
    // The scene that plays has the new parts from now on
    for (const string& part : t->parts) {
        const Shape::Unit* u = scene.empty() ? nullptr : shape().find(Shape::SCENE, scene);
        if (!u || u->has(part) || !shape().find(Shape::PART, part)) continue;
        const Shape::Unit unit = *u;
        writeUnit(unit, withPart(codeOf(unit), part));
        Block b;
        if (blockAt(unit.first, b)) evaluate(blockText(b), true);
    }
    string names;
    for (const string& p : t->parts) names += (names.empty() ? "" : ", ") + p;
    say(decode(names.empty() ? "it" : names) + U" is in the piece. Undo brings back what was there");
}

// Puts the code of a part in place of the old one, or at the end.
inline void App::putPart(const string& name, const std::vector<Text>& code) {
    if (const Shape::Unit* u = shape().find(Shape::PART, name)) { writeUnit(Shape::Unit(*u), code); return; }
    const auto all = shape().all(Shape::PART);
    putAfter(all.empty() ? shape().units.empty() ? nullptr : &shape().units.back() : all.back(), code);
}

// The part that something is for: the one that was chosen, or one of the same family.
inline string App::partFor(const string& family, bool melody) {
    const std::vector<Text> code = partCode(target);
    const bool fits = !code.empty() && (family == YOURS || isMelody(code) == melody);
    if (fits && (byHand || family == YOURS || familyOf(target) == family)) return target;
    for (const Shape::Unit* u : shape().all(Shape::PART)) if (familyOf(u->name) == family && isMelody(codeOf(*u)) == melody) return u->name;
    if (fits && familyOf(target).empty() && !target.empty()) return target;
    const string base = family == "arps" ? "arp" : family == "leads" ? "lead" : family == YOURS ? melody ? "tune" : "beat" : family;
    return shape().find(Shape::PART, base) ? copyName(base, [this](const string& n) { return shape().find(Shape::PART, n) != nullptr; }) : base;
}

inline void App::tryIdea(const Idea& i) {
    if (loading) { say(U"not while something is on its way"); return; }
    beginTrial();
    lines = trial->lines;                      // each choice starts from what was there
    line = trial->line;
    col = trial->col;
    findHome();
    std::set<string> parts, sounds;
    if (i.kind == Idea::BEAT) {
        const std::vector<std::vector<Text>> all = partsOf(i.code);
        for (const std::vector<Text>& beat : all) {
            const string own = Compiler::partName(plain(beat[0]));
            const string itsFamily = i.family == YOURS ? YOURS : familyOf(own), name = partFor(itsFamily, false);
            std::vector<Text> code = partCode(name);
            if (code.empty()) code = freshPart(name, itsFamily);
            putPart(name, withBeat(code, beat));
            parts.insert(name);
            if (all.size() == 1) target = name;
        }
        if (!parts.count(target)) target = *parts.begin();
    } else if (i.kind == Idea::MELODY) {
        const string name = partFor(i.family, true);
        std::vector<Text> code = partCode(name);
        if (code.empty()) code = freshPart(name, i.family == YOURS ? "leads" : i.family);
        std::vector<std::vector<Text>> all;
        for (const Shape::Unit* u : shape().all(Shape::PART)) all.push_back(codeOf(*u));
        const string& home = Compiler::home();
        putPart(name, withMelody(code, i, aroundOf(all, name, home), !home.empty()));
        parts.insert(target = name);
    } else {
        if (partCode(target).empty()) { say(U"choose the part that it is for"); dropTrial(); return; }
        putSound(i);
        parts.insert(target);
    }
    chosenIdea = i.family + "/" + i.name;
    codeScroll = 0;
    renaming = false;
    changed = now();
    // Parts that only the last choice had are gone again
    for (const string& p : std::set<string>(trial->parts)) {
        Block b;
        if (parts.count(p)) continue;
        if (findPart(p, b)) { parts.insert(p); continue; }
        if (playing.erase(p)) player.drop(p);
        known.erase(p);
        trial->parts.erase(p);
    }
    hear(parts);
    trial->shown = {};
    for (const string& p : parts) if (partCode(p) != partOfTrial(p)) trial->shown.insert(p);
}

inline std::vector<Text> App::partOfTrial(const string& part) const {
    const Shape s = shapeOf(trial->lines);
    const Shape::Unit* u = s.find(Shape::PART, part);
    return u ? std::vector<Text>(trial->lines.begin() + u->first, trial->lines.begin() + u->last + 1) : std::vector<Text>();
}

// A sound goes under the part, which plays it instead of its own.
inline void App::putSound(const Idea& i) {
    std::vector<Text> code = partsOf(i.code)[0], part = partCode(target);
    string name = shapeOf(code).units[0].name;
    const Shape::Unit* there = shape().find(Shape::SOUND, name);
    const bool same = there && codeOf(*there) == code;
    if (!same && soundTaken(name)) {
        const string was = name;
        name = copyName(was, [this](const string& n) { return soundTaken(n); });
        code[0].replace(plain(code[0]).find(was, 6), was.size(), decode(name));
    }
    const string old = mainSound(part);
    if (old.empty()) writeSound(part, name);
    for (const SoundText& t : ::soundTexts(part, 0, int(part.size()) - 1)) {
        const std::vector<SoundWord> words = soundWords(plain(part[size_t(t.line)]), t.from, t.to);
        for (size_t w = words.size(); w-- > 0;)
            if (words[w].sound + (words[w].n.empty() ? "" : ":" + words[w].n) == old) part[size_t(t.line)].replace(words[w].from, words[w].to - words[w].from, decode(name));
    }
    // A plain filter in the part would hold the one of the sound still
    const bool filter = std::any_of(code.begin(), code.end(), [](const Text& l) { return plain(l).compare(0, 6, "  lpf ") == 0; });
    const std::vector<Group> groups = groupsOf(part);
    for (size_t g = groups.size(); filter && g-- > 0;)
        if (!groups[g].off && (groups[g].word == "lpf" || groups[g].word == "res") && groups[g].value.find("knob") == string::npos && !isPattern(groups[g])) switchLines(part, groups[g]);
    putPart(target, part);
    if (!same) putUnder(target, code);
}

inline void App::tryMove(Move m) {
    if (shelfKind == Idea::SOUND) { say(U"the moves are for beats and melodies"); return; }
    const std::vector<Text> part = partCode(target);
    if (part.empty()) { say(U"choose something first"); return; }
    static std::mt19937 chance{std::random_device{}()};
    const Moved r = moved(part, m, chance());
    if (r.part.empty()) { say(decode(r.says)); return; }
    changeTarget(target, r.part);
    say(decode(target + ": " + r.says));
}

inline void App::changeTarget(const string& part, const std::vector<Text>& code) {
    beginTrial();
    putPart(part, code);
    chosenIdea.clear();
    changed = now();
    trial->shown.insert(part);
    hear({part});
}

inline void App::tapStep(const string& part, int i) {
    std::vector<Text> code = partCode(part);
    Steps16 steps;
    if (!readSteps16(code, steps)) return;
    const string sound = mainSound(code);
    steps[size_t(i)] = steps[size_t(i)].empty() ? sound : "";
    if (std::all_of(steps.begin(), steps.end(), [](const string& s) { return s.empty(); })) { say(U"the last one stays. Mute the part instead"); return; }
    writeSound(code, writeSteps16(steps));
    target = part;
    changeTarget(part, code);
}

inline void App::tapLine(const string& part, int group) {
    std::vector<Text> code = partCode(part);
    const std::vector<Group> all = groupsOf(code);
    if (group < 0 || group >= int(all.size())) return;
    target = part;
    switchLines(code, all[size_t(group)]);
    changeTarget(part, code);
    say(decode(all[size_t(group)].word) + (all[size_t(group)].off ? U" is on" : U" is off"));
}

// A line that the part can do without.
inline bool App::canSwitch(const Group& g) { return !g.word.empty() && (g.off || (!isSource(g) && g.word != "sound")); }

// ---- keeping your own

// The pattern or the sound that is looked at, wherever that is.
inline void App::keepIdea() {
    string name, code;
    Idea::Kind kind = Idea::BEAT;
    if (page == FILES_PAGE) { keepTake(); return; }
    const Shape::Unit* u = page == LIBRARY_PAGE ? shape().find(Shape::PART, target) : page == SOUND_PAGE ? shape().find(Shape::SOUND, patch.name) : unitAt(line);
    if (page == LIBRARY_PAGE && shelfKind == Idea::SOUND) {
        const std::vector<const Shape::Unit*> all = soundsOf(shape(), target);
        u = all.empty() ? nullptr : all[0];
        if (!u && !partCode(target).empty()) { say(U"this sound is one of the engine's own, there is nothing to keep"); return; }
    }
    if (page == SOUND_PAGE && !u) { say(U"change something first, then it is a sound of your own"); return; }
    if (!u || (u->kind != Shape::PART && u->kind != Shape::SOUND)) { say(U"go to a part or a sound to keep it"); return; }
    name = u->name;
    if (u->kind == Shape::SOUND) {
        kind = Idea::SOUND;
        for (const Text& l : codeOf(*u)) code += encode(l) + "\n";
    } else {
        kind = isMelody(codeOf(*u)) ? Idea::MELODY : Idea::BEAT;
        code = patternOf(codeOf(*u));
    }
    listKept();
    for (const Idea& i : kept) if (i.kind == kind && i.code == code) { say(U"it is in the library already, as " + decode(i.name)); return; }
    string free;
    name.resize(std::min(name.size(), Shelf::LONGEST - 4));
    for (int k = 1; free.empty(); k++) {
        const string n = name + (k > 1 ? " " + std::to_string(k) : "");
        if (!Shelf::there(keptFolder(kind) + "/" + n + ".slop")) free = n;
    }
    mkdir((shelf.folder + "/library").c_str(), 0755);
    mkdir(keptFolder(kind).c_str(), 0755);
    if (!writeWhole(keptFolder(kind) + "/" + free + ".slop", code)) { say(U"the card can't be written"); return; }
    listKept();
    if (page == LIBRARY_PAGE) {
        family = YOURS;
        shelfKind = kind;
        chosenIdea = YOURS + "/" + free;
        const std::vector<const Idea*> all = shown();
        for (size_t i = 0; i < all.size(); i++) if (all[i]->name == free) ideaPage = int(i) / perIdeaPage(all.size());
    }
    say(U"kept as " + decode(free) + (page == LIBRARY_PAGE ? U". Tap it once more to give it a name" : U", in the library under yours"));
}

inline const Idea* App::ownIdea() const {
    if (family != YOURS) return nullptr;
    for (const Idea& i : kept) if (i.kind == shelfKind && YOURS + "/" + i.name == chosenIdea) return &i;
    return nullptr;
}

// It goes to a folder beside the others, so it isn't lost.
inline void App::removeIdea() {
    const Idea* i = ownIdea();
    if (!i) return;
    const string name = i->name, from = keptFolder(shelfKind) + "/" + name + ".slop", folder = shelf.folder + "/library/removed";
    mkdir(folder.c_str(), 0755);
    string to = folder + "/" + name + ".slop";
    for (int k = 2; Shelf::there(to); k++) to = folder + "/" + name + " " + std::to_string(k) + ".slop";
    if (rename(from.c_str(), to.c_str()) != 0) { say(U"that didn't work"); return; }
    listKept();
    chosenIdea.clear();
    renaming = false;
    ideaPage = 0;
    say(decode(name) + U" is out of the library. The piece keeps what it has");
}

inline void App::finishRenaming() {
    renaming = false;
    const Idea* i = ownIdea();
    while (!newName.empty() && newName.back() == ' ') newName.pop_back();
    if (!i || newName == i->name || newName.empty()) return;
    const string folder = keptFolder(shelfKind) + "/";
    if (!Shelf::named(newName) || Shelf::there(folder + newName + ".slop")) { say(U"there is one called that already"); return; }
    if (rename((folder + i->name + ".slop").c_str(), (folder + newName + ".slop").c_str()) != 0) { say(U"that name doesn't work"); return; }
    listKept();
    chosenIdea = YOURS + "/" + newName;
}

// The sound of the part, on the page with its modules.
inline void App::editSound() {
    if (trial) takeTrial();
    if (!shape().find(Shape::PART, target)) { say(U"choose the part whose sound it is"); return; }
    turnPage(1);
    const std::vector<const Shape::Unit*> sounds = soundsOf(shape(), target);
    headAt = sounds.empty() ? shape().find(Shape::PART, target)->first : sounds[0]->first;
}

// ---- where everything is

inline std::vector<App::Area> App::libraryPlaces() const {
    std::vector<Area> all;
    int x = 28;
    for (const string& f : families()) {
        const int w = int(f.size()) * screen.cw + 28;
        all.push_back({Area::FAMILY, 0, f, x, 98, w, 40});
        x += w + 8;
    }
    const std::vector<const Idea*> list = shown();
    const int per = perIdeaPage(list.size()), from = std::min(ideaPage * per, std::max(int(list.size()) - 1, 0) / per * per);
    constexpr int W = 180, H = 88, GAP = 8;
    for (int k = 0; k < std::min(per, int(list.size()) - from); k++) all.push_back({Area::IDEA, from + k, list[size_t(from + k)]->name, 28 + k % 4 * (W + GAP), 150 + k / 4 * (H + GAP), W, H});
    if (int(list.size()) > per) all.push_back({Area::MORE, 0, "", 28 + 3 * (W + GAP), 150 + H + GAP, W, H});
    x = 28;
    int y = PARTS_Y;
    const auto parts = shape().all(Shape::PART);
    int letters = 0;
    for (const Shape::Unit* u : parts) letters += int(u->name.size());
    const bool tight = letters * screen.cw + int(parts.size()) * 26 > 744;
    for (const Shape::Unit* u : parts) {
        const int w = int(u->name.size()) * (tight ? 8 : screen.cw) + 20;
        if (x + w > 772) break;
        all.push_back({Area::PART_NAME, tight, u->name, x, y, w, 36});
        x += w + 6;
    }
    y = ROWS_Y;
    int more = 0;
    for (const string& part : shownParts()) {
        if (shelfKind != Idea::BEAT || more++ >= 4) break;
        Steps16 steps;
        const std::vector<Text> code = partCode(part);
        if (isMelody(code)) continue;
        if (readSteps16(code, steps)) for (int i = 0; i < 16; i++) all.push_back({Area::STEP, i, part, 124 + i * 40 + i / 4 * 3, y, 36, 36});
        else all.push_back({Area::NO_STEPS, 0, part, 124, y, 648, 36});
        y += 44;
    }
    if (shelfKind != Idea::BEAT || y == ROWS_Y) { all.push_back({Area::ROLL, 0, target, 28, y, 744, 88}); y += 96; }
    const int top = y + 14, rows = (MOVES_Y - 10 - top) / screen.ch;
    int row = -codeScroll;
    auto put = [&](const string& part, int l, int group) {
        if (row >= 0 && row < rows) all.push_back({Area::CODE, group, part, 28, top + row * screen.ch, 744, screen.ch, l});
        row++;
    };
    for (const string& part : shownParts()) {
        const Shape::Unit* u = shape().find(Shape::PART, part);
        if (!u) continue;
        const std::vector<Group> groups = groupsOf(codeOf(*u));
        for (int l = u->first; l <= u->last; l++) {
            int group = -1;
            for (size_t g = 0; g < groups.size(); g++) if (groups[g].first == l - u->first && canSwitch(groups[g])) group = int(g);
            if (!blank(lines[size_t(l)])) put(part, l, group);
        }
        if (shelfKind != Idea::SOUND) continue;
        for (const Shape::Unit* v : soundsOf(shape(), part)) for (int l = v->first; l <= v->last; l++) if (!blank(lines[size_t(l)])) put(part, l, -1);
    }
    if (shelfKind == Idea::SOUND && shape().find(Shape::PART, target)) all.push_back({Area::EDIT, 0, "edit", 28, MOVES_Y, W, 52});
    all.push_back({Area::END, row + codeScroll - rows, "", 0, top, 0, rows * screen.ch});       // how far it can scroll
    if (shelfKind != Idea::SOUND) {
        static const char* const NAMES[] = {"fuller", "thinner", "another", "stranger"};
        for (int i = 0; i < 4; i++) all.push_back({Area::MOVE, i, NAMES[i], 28 + i * (W + GAP), MOVES_Y, W, 52});
    }
    return all;
}

// What a choice changed, or the part that was chosen.
inline std::vector<string> App::shownParts() const {
    std::vector<string> all;
    if (trial && trial->shown.size() > 1 && trial->shown.count(target))
        for (const Shape::Unit* u : shape().all(Shape::PART)) if (trial->shown.count(u->name)) all.push_back(u->name);
    if (all.empty() && shape().find(Shape::PART, target)) all.push_back(target);
    return all;
}

// ---- keys and touch

inline bool App::libraryKey(int code, char32_t sign) {
    if (renaming) {
        if (code == KeyPress::ENTER) finishRenaming();
        else if (code == KeyPress::ESCAPE) renaming = false;
        else if (code == KeyPress::BACKSPACE) { if (!newName.empty()) newName.pop_back(); }
        else if (sign && sign < 127 && Shelf::letter(char(sign)) && newName.size() < Shelf::LONGEST && !(sign == U' ' && newName.empty())) newName += char(sign);
        return true;
    }
    if (code == KeyPress::ESCAPE) {
        if (trial) { dropTrial(); say(U"back to what was there"); }
        else turnPage(0);
        return true;
    }
    if (code == KeyPress::ENTER) { press(0); return true; }
    if (code == KeyPress::TAB) { showKind((shelfKind + 1) % 3); return true; }
    if (code == KeyPress::PAGE_UP || code == KeyPress::PAGE_DOWN) {
        const std::vector<string> all = families();
        const size_t at = size_t(std::find(all.begin(), all.end(), family) - all.begin()) + all.size() + (code == KeyPress::PAGE_UP ? size_t(-1) : 1);
        family = all[at % all.size()];
        ideaPage = 0;
        return true;
    }
    if (code == KeyPress::UP || code == KeyPress::DOWN || code == KeyPress::LEFT || code == KeyPress::RIGHT) {
        const std::vector<const Idea*> all = shown();
        if (all.empty()) return true;
        int at = -1;
        for (size_t i = 0; i < all.size(); i++) if (all[i]->family + "/" + all[i]->name == chosenIdea) at = int(i);
        const int to = at < 0 ? 0 : at + (code == KeyPress::UP ? -4 : code == KeyPress::DOWN ? 4 : code == KeyPress::LEFT ? -1 : 1);
        if (to < 0 || to >= int(all.size())) return true;
        ideaPage = to / perIdeaPage(all.size());
        tryIdea(Idea(*all[size_t(to)]));
        return true;
    }
    if (sign == U'f') tryMove(FULLER);
    else if (sign == U't') tryMove(THINNER);
    else if (sign == U'a') tryMove(ANOTHER);
    else if (sign == U's') tryMove(STRANGER);
    else if (sign == U'e' && shelfKind == Idea::SOUND) editSound();
    else return false;
    return true;
}

inline void App::libraryFinger() {
    if (finger.down && finger.fresh) {
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        fingerScroll = codeScroll;
    } else if (finger.down && finger.ours) {
        if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14) finger.moved = true;
        if (finger.moved && finger.y0 > ROWS_Y + 40) codeScroll = std::max(0, fingerScroll + (finger.y0 - finger.y) / screen.ch);
    } else if (!finger.down && finger.ours) {
        finger.ours = false;
        if (finger.moved) return;
        const int x = finger.x0 - screen.ox, y = finger.y0 - screen.oy;
        for (const Area& p : libraryPlaces()) if (x >= p.x - 3 && x < p.x + p.w + 3 && y >= p.y && y < p.y + p.h + 4) { libraryTap(p); return; }
    }
}

inline void App::libraryTap(const Area& p) {
    if (renaming && p.kind != Area::IDEA) finishRenaming();
    if (p.kind == Area::FAMILY) { family = p.name; ideaPage = 0; }
    else if (p.kind == Area::MORE) { const int n = int(shown().size()), per = perIdeaPage(size_t(n)); ideaPage = (ideaPage + 1) % ((n + per - 1) / per); }
    else if (p.kind == Area::IDEA) {
        const Idea i = *shown()[size_t(p.index)];
        if (family == YOURS && chosenIdea == YOURS + "/" + i.name) {
            newName = i.name;
            renaming = !renaming;
        } else tryIdea(i);
    } else if (p.kind == Area::PART_NAME) {
        target = p.name;
        byHand = true;
        codeScroll = 0;
        if (shelfKind != Idea::SOUND) {
            const int kind = isMelody(partCode(target)) ? Idea::MELODY : Idea::BEAT;
            const string its = familyOf(target);
            if (kind != shelfKind || (!its.empty() && its != family && family != YOURS)) showKind(kind);
        }
    } else if (p.kind == Area::STEP) tapStep(p.name, p.index);
    else if (p.kind == Area::CODE) { if (p.index >= 0) tapLine(p.name, p.index); }
    else if (p.kind == Area::MOVE) tryMove(Move(p.index));
    else if (p.kind == Area::EDIT) editSound();
}

// ---- drawing

// The kinds of things, on every page that belongs to the library.
inline void App::drawKinds() {
    const int here = page == LIBRARY_PAGE ? shelfKind : page == FILES_PAGE ? 4 : 3;
    for (int i = 0; i < 5; i++) {
        const Text name = decode(KINDS[i]);
        screen.text(KIND_AT[i], 2, name, i == here ? BRIGHT : AMBER, i == here);
        if (i == here) screen.box(screen.ox + KIND_AT[i] * screen.cw, screen.oy + 3 * screen.ch - 1, int(name.size()) * screen.cw, 2, PALETTE[BRIGHT]);
    }
}

inline void App::drawLibrary() {
    screen.uncover();
    drawKinds();
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(screen.ox + x, screen.oy + y, w, h, c); };
    auto frame = [&](int x, int y, int w, int h, int thick, uint32_t c) {
        fill(x, y, w, thick, c);
        fill(x, y + h - thick, w, thick, c);
        fill(x, y, thick, h, c);
        fill(x + w - thick, y, thick, h, c);
    };
    auto write = [&](int x, int y, const string& s, uint32_t c, bool bold) { for (size_t i = 0; i < s.size(); i++) screen.letter(screen.ox + x + int(i) * screen.cw, screen.oy + y, char32_t(static_cast<unsigned char>(s[i])), c, bold); };
    auto small = [&](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(screen.ox + x, screen.oy + y, s, c, bold); };
    const bool plays = !playing.empty() && player.state() == Player::PLAYING;
    const double bar = player.bar();

    std::vector<Area> all = libraryPlaces();
    for (const Area& p : all) if (p.kind == Area::END && codeScroll > std::max(p.index, 0)) { codeScroll = std::max(p.index, 0); all = libraryPlaces(); break; }
    const std::vector<const Idea*> list = shown();
    const std::vector<string> theirs = shownParts();

    std::map<std::pair<int, int>, Glow> glow;
    std::set<string> struck;                   // parts with a note right now
    for (const Light& l : lights) {
        int at, shift;
        if (l.start > drawn || l.end <= drawn) continue;
        if (drawn < flashEnd(l)) struck.insert(l.part);
        if (!locate(l, at, shift)) continue;
        for (int c = l.from + shift; c < l.to + shift; c++) glow[{at, c}] = std::max(glow[{at, c}], drawn < flashEnd(l) ? HIT : HELD);
    }
    auto roll = [&](const std::vector<Dot>& dots, int bars, int x, int y, int w, int h, uint32_t c, bool hits) {
        for (const Dot& d : dots) {
            const int from = int(d.start / bars * w), to = int((d.start + d.length) / bars * w), high = hits ? 6 : 3;
            fill(x + from, y + int((1 - d.key) * (h - high)), hits ? 4 : std::max(to - from - 1, 2), high, c);
        }
    };

    for (const Area& p : all) {
        if (p.kind == Area::FAMILY) {
            const bool here = p.name == family;
            if (here) fill(p.x, p.y, p.w, p.h, PALETTE[AMBER]);
            else frame(p.x, p.y, p.w, p.h, 1, PALETTE[DIM]);
            write(p.x + 14, p.y + 6, p.name, here ? BACK : PALETTE[AMBER], here);
        } else if (p.kind == Area::MORE) {
            frame(p.x, p.y, p.w, p.h, 1, PALETTE[DIM]);
            write(p.x + 12, p.y + 30, "more", PALETTE[AMBER], false);
        } else if (p.kind == Area::IDEA) {
            const Idea& i = *list[size_t(p.index)];
            const bool here = chosenIdea == i.family + "/" + i.name;
            if (here) fill(p.x, p.y, p.w, p.h, 0x1C1200);
            frame(p.x, p.y, p.w, p.h, here ? 2 : 1, here ? PALETTE[BRIGHT] : PALETTE[DIM]);
            const bool typing = here && renaming;
            const string name = typing ? newName : i.name;
            if (name.size() * size_t(screen.cw) + 20 <= size_t(p.w)) write(p.x + 10, p.y + 6, name, PALETTE[here ? BRIGHT : AMBER], here);
            else small(p.x + 10, p.y + 12, name, PALETTE[here ? BRIGHT : AMBER], here);
            if (typing) {
                fill(p.x + 10, p.y + 36, p.w - 20, 1, PALETTE[BRIGHT]);
                small(p.x + 10, p.y + 56, "TYPE A NAME, ENTER", PALETTE[AMBER], false);
                continue;
            }
            const uint32_t ink = PALETTE[here ? BRIGHT : AMBER];
            if (i.kind == Idea::SOUND) {       // what it is made of
                string words;
                for (const std::vector<Text>& b : partsOf(i.code))
                    for (const Text& l : b) {
                        const string s = plain(l);
                        const size_t at = s.find_first_not_of(' ');
                        if (at == 2 && s.compare(2, 3, "out") != 0 && s.compare(2, 3, "env") != 0) words += (words.empty() ? "" : " ") + s.substr(2, s.find(' ', 2) - 2);
                    }
                small(p.x + 10, p.y + 42, upper(words.substr(0, 20)), PALETTE[here ? AMBER : DIM], false);
                if (words.size() > 20) small(p.x + 10, p.y + 60, upper(words.substr(20, 20)), PALETTE[here ? AMBER : DIM], false);
                continue;
            }
            const std::vector<Dot>& dots = pictureOf(i);
            const int bars = i.kind == Idea::BEAT ? 2 : 4;
            for (int b = 1; b < bars; b++) fill(p.x + 10 + b * (p.w - 20) / bars, p.y + 40, 1, 38, FAINT);
            roll(dots, bars, p.x + 10, p.y + 42, p.w - 20, 34, ink, i.kind == Idea::BEAT);
            if (here && plays) fill(p.x + 10 + int(std::fmod(bar, bars) / bars * (p.w - 20)), p.y + 40, 2, 38, PALETTE[ORANGE]);
        } else if (p.kind == Area::PART_NAME) {
            const bool here = std::count(theirs.begin(), theirs.end(), p.name) > 0, on = plays && playing.count(p.name) && !playing[p.name];
            if (here) for (int k = 0; k < 2; k++) for (int j = 0; j < 2; j++) {
                fill(p.x + (k ? p.w - 10 : 0), p.y + (j ? p.h - 2 : 0), 10, 2, PALETTE[BRIGHT]);
                fill(p.x + (k ? p.w - 2 : 0), p.y + (j ? p.h - 10 : 0), 2, 10, PALETTE[BRIGHT]);
            }
            const uint32_t c = PALETTE[here || struck.count(p.name) ? BRIGHT : on ? AMBER : DIM];
            if (p.index) small(p.x + 10, p.y + 10, p.name, c, here);
            else write(p.x + 10, p.y + 4, p.name, c, here);
        } else if (p.kind == Area::STEP || p.kind == Area::NO_STEPS) {
            if (!p.index) small(28, p.y + 10, p.name.substr(0, 11), PALETTE[p.name == target ? BRIGHT : AMBER], p.name == target);
            if (p.kind == Area::NO_STEPS) { small(p.x, p.y + 10, "IT IS MORE THAN A ROW OF STEPS. ITS CODE IS BELOW", PALETTE[DIM], false); continue; }
            Steps16 steps;
            if (!readSteps16(partCode(p.name), steps)) continue;
            const bool on = !steps[size_t(p.index)].empty(), here = plays && int(std::fmod(bar, 1) * 16) == p.index;
            if (on) fill(p.x, p.y, p.w, p.h, PALETTE[here ? BRIGHT : AMBER]);
            else frame(p.x, p.y, p.w, p.h, 1, PALETTE[here ? AMBER : p.index % 4 ? DIM : AMBER]);
            if (here && !on) fill(p.x + 14, p.y + 14, 8, 8, PALETTE[AMBER]);
        } else if (p.kind == Area::ROLL) {
            for (int b = 0; b <= 4; b++) fill(p.x + b * (p.w - 1) / 4, p.y, 1, p.h, b % 4 ? FAINT : PALETTE[DIM]);
            const std::vector<Text> code = partCode(target);
            if (code.empty()) { write(p.x + 14, p.y + 30, shelfKind == Idea::SOUND ? "Choose the part that it is for" : "Choose one, and you hear it", PALETTE[AMBER], false); continue; }
            string whole = Compiler::home() + "\n";
            for (const Text& l : code) whole += encode(l) + "\n";
            if (rolled.first != whole) rolled = {whole, dotsOf(code, 4)};
            roll(rolled.second, 4, p.x + 2, p.y + 6, p.w - 4, p.h - 12, PALETTE[AMBER], false);
            if (plays) fill(p.x + 2 + int(std::fmod(bar, 4) / 4 * (p.w - 4)), p.y, 2, p.h, PALETTE[ORANGE]);
        } else if (p.kind == Area::CODE) {
            const Text& l = lines[size_t(p.line)];
            const string s = plain(l);
            const bool off = l[std::min(l.find_first_not_of(U' '), l.size() - 1)] == U'#', head = l[0] != U' ';
            if (p.index >= 0) {
                frame(p.x, p.y + 6, 16, 16, 1, PALETTE[off ? DIM : AMBER]);
                if (!off) fill(p.x + 4, p.y + 10, 8, 8, PALETTE[BRIGHT]);
            }
            const size_t wide = size_t((744 - 32) / screen.cw), name = head ? Compiler::partName(s).size() : 0;
            for (size_t c = 0; c < std::min(l.size(), wide); c++) {
                auto it = glow.find({p.line, int(c)});
                if (it != glow.end()) fill(p.x + 32 + int(c) * screen.cw, p.y, screen.cw, screen.ch, it->second == HIT ? PALETTE[AMBER] : FAINT);
                screen.letter(screen.ox + p.x + 32 + int(c) * screen.cw, screen.oy + p.y, l[c], it != glow.end() && it->second == HIT ? BACK : PALETTE[off ? DIM : c < name || it != glow.end() ? BRIGHT : AMBER], c < name);
            }
        } else if (p.kind == Area::END) {
            fill(28, p.y - 8, 744, 1, PALETTE[DIM]);
            if (p.index > codeScroll) small(744, p.y + p.h - 18, "MORE", PALETTE[DIM], false);
        } else if (p.kind == Area::MOVE || p.kind == Area::EDIT) {
            fill(p.x, p.y, p.w, p.h, PALETTE[DIM]);
            for (int j = 0; j < 10; j++) fill(p.x + p.w - 10 + j, p.y + p.h - j - 1, 10 - j, 1, BACK);
            write(p.x + 12, p.y + 12, p.name, BACK, true);
            small(p.x + p.w - 32, p.y + 18, upper(p.name.substr(0, 1)), BACK, true);
        }
    }
    if (list.empty()) {
        write(28, 176, "Nothing of yours yet.", PALETTE[AMBER], false);
        write(28, 176 + screen.ch, "Go to a part or a sound and press keep.", PALETTE[AMBER], false);
    }
    // What is wrong with the code, what was said, or what to do now
    string says;
    for (const string& part : theirs) {
        const Shape::Unit* u = shape().find(Shape::PART, part);
        auto m = u ? messages.find(blockText({u->first, u->last})) : messages.end();
        if (m != messages.end()) says = plain(m->second.text);
    }
    if (now() < hintUntil) says = plain(hint);
    else if (says.empty() && trial) says = "Enter takes it, Escape goes back";
    write(28, MOVES_Y + 62, says.substr(0, size_t(744 / screen.cw)), PALETTE[AMBER], false);
}
