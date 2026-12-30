// The code page tells scenes, parts and sounds apart. The scenes are in a strip
// above the code, and their text is only shown to edit it. Behind the name of a
// part are marks, one for each scene it can play in. A sound stands under the
// part that plays it. Holding a finger on one of them offers what can be done.

#pragma once

#include "app.hpp"

// ---- what is where in the text

inline const Shape& App::shape() const {
    if (shaped != lines) { shaped = lines; itsShape = shapeOf(lines); }
    return itsShape;
}

// The lines of a scene are hidden, unless the cursor or a selection is in it.
inline bool App::hidden(int at, int cursor) const {
    const Shape& s = shape();
    const int unit = s.at[size_t(at)];
    if (unit < 0 || s.units[size_t(unit)].kind != Shape::SCENE) return false;
    const Shape::Unit& u = s.units[size_t(unit)];
    const int end = std::min(u.last + 1, u.gap);       // with one empty line
    if (at > end || (cursor >= u.first && cursor <= end)) return false;
    if (!Editor::selected()) return true;
    const auto [a, b] = selection();
    return a.line > end || b.line < u.first;
}

// To the closest line that is not in a scene.
inline void App::leaveScene() {
    line = std::clamp(line, 0, int(lines.size()) - 1);
    anchor.line = -1;
    for (int by : {1, -1})
        for (int i = line; i >= 0 && i < int(lines.size()); i += by)
            if (!hidden(i, -1)) {
                if (i != line) { line = i; col = 0; }
                col = std::clamp(col, 0, int(lines[size_t(i)].size()));
                return;
            }
}

inline void App::move(int down, int right, bool extend) {
    const int was = line, wasCol = col;
    Editor::move(down, right, extend);
    if (extend || line == was || !hidden(line, was)) return;
    const int by = line > was ? 1 : -1;
    int to = line;
    while (to >= 0 && to < int(lines.size()) && hidden(to, was)) to += by;
    if (to < 0 || to >= int(lines.size())) for (to = line; to != was && hidden(to, was);) to -= by;
    if (to == was) col = wasCol;
    else col = right ? (by > 0 ? 0 : int(lines[size_t(to)].size())) : std::min(wasCol, int(lines[size_t(to)].size()));
    line = to;
}

// They would join the line with one that can't be seen.
inline void App::backspace() {
    if (!Editor::selected() && col == 0 && line > 0 && hidden(line - 1, line)) return;
    Editor::backspace();
}
inline void App::forwardDelete() {
    if (!Editor::selected() && col == int(lines[size_t(line)].size()) && line + 1 < int(lines.size()) && hidden(line + 1, line)) return;
    Editor::forwardDelete();
}

// The block of the cursor. An empty line after a hidden scene is not in it.
inline bool App::here(Block& b) const {
    if (!blockAt(line, b)) return false;
    return line <= b.last || sceneOf(lines[size_t(b.first)]).empty() || !hidden(b.first, line);
}

inline const Shape::Unit* App::unitAt(int at) const {
    const Shape& s = shape();
    return at < 0 || at >= int(s.at.size()) || s.at[size_t(at)] < 0 ? nullptr : &s.units[size_t(s.at[size_t(at)])];
}

inline std::vector<Text> App::codeOf(const Shape::Unit& u) const { return {lines.begin() + u.first, lines.begin() + u.last + 1}; }

inline Text App::headingOf(const Shape::Unit& u) const {
    if (u.users.empty()) return U"sound " + decode(u.name);
    Text t = U"sound of ";
    for (size_t i = 0; i < u.users.size(); i++) t += (i ? U", " : U"") + decode(u.users[i]);
    if (std::find(u.users.begin(), u.users.end(), u.name) == u.users.end()) t += U"  " + decode(u.name);
    return t.size() > 48 ? t.substr(0, 46) + U".." : t;
}

// ---- changing it

// Puts code after everything that belongs to a unit, and says where it starts.
inline int App::putAfter(const Shape::Unit* u, std::vector<Text> code) {
    const Shape& s = shape();
    int at = 0;
    if (u) {
        const Shape::Unit& end = s.units[s.endOf(*u)];
        at = end.gap + 1;
        if (end.gap == end.last) code.insert(code.begin(), U"");
    }
    const int start = at + (!code.empty() && blank(code[0]));
    if (at < int(lines.size())) code.push_back(U"");
    if (line >= at) line += int(code.size());
    lines.insert(lines.begin() + at, code.begin(), code.end());
    changed = now();
    return start;
}

// A synth with the name of a sound that is there would replace it.
inline bool App::soundTaken(const string& name) const {
    return shape().find(Shape::SOUND, name) || SYNTHS.count(name) || !sampleFiles(name).empty();
}

inline void App::copyUnit(const Shape::Unit& unit) {
    const Shape::Unit u = unit;                // the text changes below
    if (u.kind == Shape::OTHER) { say(U"only a part, a sound or a scene can be copied"); return; }
    const string name = copyName(u.name, [&](const string& n) { return u.kind == Shape::SOUND ? soundTaken(n) : shape().find(u.kind, n) != nullptr; });
    std::vector<Text> code = codeOf(u);
    code[0].replace(plain(code[0]).find(u.name, u.kind == Shape::PART ? 0 : 6), u.name.size(), decode(name));
    remember('x');
    anchor.line = -1;
    const Shape& s = shape();
    const int at = putAfter(u.kind == Shape::SOUND ? &s.units.back() : &s.units[size_t(&unit - s.units.data())], code);
    const Text copy = decode(name);
    if (u.kind == Shape::SCENE) {
        say(copy + U" is a copy of " + decode(u.name) + U". Tap marks to change it");
        if (!hidden(line, -1)) return;
        line = at;                             // it was open, so the copy is too
    } else {
        line = at;
        say(u.kind == Shape::SOUND ? U"use it in a part: sound " + copy : s.all(Shape::SCENE).empty() ? copy + U" is a copy. Run it to hear it" : copy + U" is a copy. Tap a mark to put it in a scene");
    }
    col = 0;
    follow = true;
}

inline void App::removeUnit(const Shape::Unit& unit) {
    const Shape::Unit u = unit;
    remember('x');
    anchor.line = -1;
    lines.erase(lines.begin() + u.first, lines.begin() + u.gap + 1);
    if (lines.empty()) lines.push_back(U"");
    if (line > u.gap) line -= u.gap - u.first + 1;
    else if (line >= u.first) { line = u.first; col = 0; }
    if (u.kind == Shape::PART) {               // out of the scenes too, and silent
        const std::vector<Shape::Unit> units = shape().units;
        for (size_t i = units.size(); i-- > 0;) {
            const Shape::Unit& scene = units[i];
            if (scene.kind == Shape::SCENE && scene.has(u.name)) writeUnit(scene, withoutPart(codeOf(scene), u.name));
        }
        if (playing.erase(u.name)) player.drop(u.name);
        away.erase(u.name);
        hush();
    }
    leaveScene();
    say(decode(u.name) + U" is gone. Undo brings it back");
}

inline void App::writeUnit(const Shape::Unit& u, const std::vector<Text>& code) {
    Text t;
    for (const Text& l : code) t += l + U"\n";
    replaceBlock({u.first, u.last}, t);
    changed = now();
}

// A part goes into a scene or out of it. When that scene plays, it is heard at the next bar.
inline void App::changeScene(const string& scene, const std::vector<Text>& code, const Text& what) {
    const Shape::Unit* u = shape().find(Shape::SCENE, scene);
    if (!u || codeOf(*u) == code) return;
    remember('x');
    anchor.line = -1;
    writeUnit(Shape::Unit(*u), code);
    follow = false;
    say(what);
    const string goal = cueing ? cueing->scene : this->scene;
    if (started && goal == scene && !playing.empty() && player.state() == Player::PLAYING) runBlock(shape().find(Shape::SCENE, scene)->first);
}

inline void App::toggleMark(const string& part, const string& scene) {
    const Shape::Unit* u = shape().find(Shape::SCENE, scene);
    if (!u) return;
    const std::vector<Text> code = codeOf(*u);
    const Text p = decode(part), s = decode(scene);
    if (!u->has(part)) changeScene(scene, withPart(code, part), p + U" plays in " + s + U" now");
    else if (u->parts.size() == 1) say(s + U" needs at least one part");
    else changeScene(scene, withoutPart(code, part), p + U" is out of " + s);
}

// With the lines it has in the scene that plays.
inline void App::carryTo(const string& part, const string& to) {
    const Shape::Unit *from = shape().find(Shape::SCENE, scene), *u = shape().find(Shape::SCENE, to);
    if (!u) return;
    std::vector<Text> changes;
    if (from && from != u) changes = changesIn(codeOf(*from), part);
    if (u->has(part) && changes.empty()) { say(decode(part) + U" is in " + decode(to) + U" already"); return; }
    changeScene(to, withPart(codeOf(*u), part, changes), decode(part) + U" plays in " + decode(to) + (changes.empty() ? U" now" : U", as it does in " + decode(scene)));
}

// A new scene has what plays now, or everything.
inline void App::newScene() {
    const Shape& s = shape();
    const Shape::Unit* from = s.find(Shape::SCENE, scene);
    std::vector<string> all, heard;
    for (const Shape::Unit* p : s.all(Shape::PART)) {
        all.push_back(p->name);
        auto it = playing.find(p->name);
        if (it != playing.end() && !it->second && player.state() != Player::STOPPED) heard.push_back(p->name);
    }
    if (all.empty()) { say(U"write a part first, like: kick: bd*4"); return; }
    const bool now = !heard.empty();
    string name;
    for (const char* n : {"intro", "build", "drop", "break", "outro"}) if (name.empty() && !s.find(Shape::SCENE, n)) name = n;
    if (name.empty()) name = copyName("scene", [&](const string& n) { return s.find(Shape::SCENE, n) != nullptr; });
    std::vector<Text> code = {U"scene " + decode(name)};
    for (const string& p : now ? heard : all) code = withPart(code, p, from && now ? changesIn(codeOf(*from), p) : std::vector<Text>());
    remember('x');
    anchor.line = -1;
    const std::vector<const Shape::Unit*> scenes = s.all(Shape::SCENE);
    const bool tempo = !s.units.empty() && lines[size_t(s.units[0].first)].compare(0, 6, U"tempo ") == 0;
    putAfter(!scenes.empty() ? scenes.back() : tempo ? &s.units[0] : nullptr, code);
    say(U"scene " + decode(name) + (now ? U" has what plays now" : U" has every part. Tap marks to change it"));
}

inline void App::tidyUp() {
    std::vector<int> from;
    const std::vector<Text> fresh = tidied(lines, from);
    if (fresh == lines) { say(U"every sound is under its part already"); return; }
    remember('x');
    anchor.line = -1;
    const auto at = std::find(from.begin(), from.end(), line);
    lines = fresh;
    line = at == from.end() ? 0 : int(at - from.begin());
    col = std::clamp(col, 0, int(lines[size_t(line)].size()));
    if (hidden(line, -1)) leaveScene();
    say(U"each sound is under its part now");
}

// A part gets a sound for itself instead of one that it shares.
inline void App::ownCopy(const string& part) {
    const Shape::Unit *p = shape().find(Shape::PART, part), *u = shape().find(Shape::SOUND, patch.name);
    if (!p || !u) return;
    auto taken = [this](const string& n) { return soundTaken(n); };
    const string was = u->name, name = taken(part) ? copyName(was, taken) : part;
    remember('x');
    anchor.line = -1;
    std::vector<Text> code = codeOf(*u);
    code[0].replace(plain(code[0]).find(was, 6), was.size(), decode(name));
    for (const SoundText& t : ::soundTexts(lines, p->first, p->last)) {
        const std::vector<SoundWord> words = soundWords(plain(lines[size_t(t.line)]), t.from, t.to);
        for (size_t i = words.size(); i-- > 0;) if (words[i].sound == was) lines[size_t(t.line)].replace(words[i].from, was.size(), decode(name));
    }
    col = std::min(col, int(lines[size_t(line)].size()));
    putUnder(part, code);
    headed = headed == was ? name : headed;
    showSynth(name);
    if (playing.count(part)) alsoRun = part;
    runSynth();
    say(decode(part) + U" has a sound of its own now");
}

// A sound goes right under a part, and its other sounds.
inline void App::putUnder(const string& part, std::vector<Text> code) {
    const Shape& s = shape();
    const Shape::Unit* p = s.find(Shape::PART, part);
    if (!p) return;
    const Shape::Unit& end = s.units[s.endOf(*p)];
    const int at = end.last + 1;
    if (end.gap == end.last && at < int(lines.size())) code.push_back(U"");
    if (line >= at) line += int(code.size());
    lines.insert(lines.begin() + at, code.begin(), code.end());
    changed = now();
}

// ---- the strip

inline std::vector<App::Tile> App::tiles() {
    std::vector<Tile> all;
    const auto scenes = shape().all(Shape::SCENE);
    std::map<string, string> keys;             // what starts each of them
    for (auto& k : programmed()) if (k.second.key && k.second.key->action == "scene") keys.emplace(k.second.key->part, "F" + std::to_string(k.first));
    int letters = 0, more = 0;
    for (auto* u : scenes) {
        letters += int(u->name.size());
        if (keys.count(u->name)) more += int(keys[u->name].size()) * 8 + 8;
    }
    const int n = int(scenes.size()), GAP = 6, LAST = 48, room = screen.cols * screen.cw - 2 * 28 - (n ? LAST : 0) - GAP * n;
    const bool tight = letters * screen.cw + 28 * n + more > room;
    int x = 28;
    for (auto* u : scenes) {
        int w = tight ? int(u->name.size()) * 8 + 16 : int(u->name.size()) * screen.cw + 28;
        const string key = keys[u->name];
        if (!key.empty()) w += int(key.size()) * 8 + 8;
        if (tight && letters * 8 + 16 * n + more > room) w = room / n;
        all.push_back({u->name, key, x, w, tight});
        x += w + GAP;
    }
    all.push_back({"", "", x, n ? LAST : 11 * screen.cw, false});
    return all;
}

inline int App::tileAt(int x, int y) {
    const std::vector<Tile> all = tiles();
    if (y >= STRIP + 46 || y < 0) return -1;
    for (int i = 0; i < int(all.size()); i++) if (x - screen.ox >= all[size_t(i)].x - 3 && x - screen.ox < all[size_t(i)].x + all[size_t(i)].w + 3) return i;
    return -1;
}

inline void App::drawStrip() {
    constexpr int HIGH = 40;
    const int top = screen.oy + 2 * screen.ch, y = STRIP - top;
    if (!strip.width) strip.resize(screen.cols * screen.cw, 2 * screen.ch);
    strip.fill(0, 0, strip.width, strip.height, BACK);
    hatch([&](int i, int j) { strip.fill(i - screen.ox, j - top, 1, 1, HATCH); }, screen.ox, top, strip.width, strip.height);
    const std::vector<Tile> all = tiles();
    const bool stopped = playing.empty() || player.state() == Player::STOPPED;
    const int over = grip.kind == Grip::NAME && finger.moved ? tileAt(finger.x, finger.y) : grip.kind == Grip::TILE ? grip.tile : -1;
    for (int i = 0; i < int(all.size()); i++) {
        const Tile& t = all[size_t(i)];
        strip.fill(t.x, y, t.w, HIGH, BACK);
        if (t.scene.empty()) {
            strip.corners(t.x, y, t.w, HIGH, 8, 2, PALETTE[i == over ? BRIGHT : DIM]);
            screen.text(strip, t.x + (all.size() > 1 ? 17 : 14), y + 6, all.size() > 1 ? U"+" : U"+ scene", i == over ? BRIGHT : AMBER);
            continue;
        }
        const bool here = t.scene == scene && !stopped, next = cueing && cueing->scene == t.scene, lit = here || i == over;
        const uint32_t ink = here ? BACK : PALETTE[next || lit ? BRIGHT : AMBER];
        if (here) strip.fill(t.x, y, t.w, HIGH, PALETTE[AMBER]);
        if (next) strip.fill(t.x, y, int(t.w * cueAmount()), HIGH, here ? PALETTE[BRIGHT] : FAINT);
        if (!here || i == over) strip.frame(t.x, y, t.w, HIGH, i == over || next ? 2 : 1, PALETTE[i == over || next ? BRIGHT : DIM]);
        if (t.small) screen.small(strip, t.x + 8, y + 12, t.scene.substr(0, size_t(std::max(t.w - 12 - (t.key.empty() ? 0 : 8 * int(t.key.size()) + 6), 8) / 8)), ink, lit);
        else screen.text(strip, t.x + 14, y + 6, decode(t.scene), ink, here || next);
        screen.small(strip, t.x + t.w - 8 - 8 * int(t.key.size()), y + 16, t.key, here ? BACK : PALETTE[next || lit ? BRIGHT : DIM], here);
        // Its text is not what plays: a corner is missing
        const Shape::Unit* u = shape().find(Shape::SCENE, t.scene);
        auto was = known.find("scene " + t.scene);
        if (here && u && was != known.end() && was->second != blockText({u->first, u->last}))
            for (int j = 0; j < 12; j++) strip.fill(t.x + t.w - 12 + j, y + j, 12 - j, 1, BACK);
    }
    if (intro) uncoverFromLeft(strip, landing(part(drawn - introSince, .1, 0.45)));
    screen.cover(strip, 2, 1);
}

// ---- the marks behind a part

inline int App::markStep() const {
    const int n = std::min(int(shape().all(Shape::SCENE).size()), MARKS);
    return n ? std::clamp(200 / n, 24, 40) : 0;
}
inline int App::marksLeft() const { return MARKS_END - markStep() * std::min(int(shape().all(Shape::SCENE).size()), MARKS); }

// The mark at a place on the screen: its part and scene.
inline bool App::markAt(int x, int y, string& part, string& scene) const {
    const int step = markStep();
    if (!step || x < marksLeft() || x >= MARKS_END + 6) return false;
    double best = 24;
    for (int r = 0; r < codeBottom() - TOP && r + scroll < int(layout.size()); r++) {
        const Visual& v = layout[size_t(r + scroll)];
        const Shape::Unit* u = unitAt(v.line);
        const double away = std::fabs(y - (screen.oy + (TOP + r + .5) * screen.ch));
        if (!u || u->kind != Shape::PART || u->first != v.line || v.from || away >= best) continue;
        best = away;
        part = u->name;
    }
    const auto scenes = shape().all(Shape::SCENE);
    scene = scenes[size_t(std::min((x - marksLeft()) / step, std::min(int(scenes.size()), MARKS) - 1))]->name;
    return best < 24;
}

// The marks, the lines that tie the sounds to their parts, and their headings.
inline void App::drawUnits() {
    const auto scenes = shape().all(Shape::SCENE);
    const int step = markStep(), from = marksLeft(), size = std::min(step - 4, 22);
    const bool stopped = playing.empty() || player.state() == Player::STOPPED;
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
    for (int r = 0; r < codeBottom() - TOP && r + scroll < int(layout.size()); r++) {
        const Visual& v = layout[size_t(r + scroll)];
        const Shape::Unit* u = unitAt(v.line);
        if (!u) continue;
        const int y = screen.oy + (TOP + r) * screen.ch, x = screen.ox + CODE * screen.cw + 6;
        if (u->kind == Shape::SOUND && u->tied && v.line <= u->last) {
            const bool first = v.line == u->first && !v.from, end = v.line == u->last && v.to == int(lines[size_t(v.line)].size());
            screen.box(x, y, 2, end ? screen.ch / 2 : screen.ch, PALETTE[DIM]);
            if (first || end) screen.box(x, y + screen.ch / 2 - 1, 14, 2, PALETTE[DIM]);
        }
        if (v.head) {
            if (u->users.empty()) plate(fill, small, screen.ox + (CODE + v.left + v.to + 1) * screen.cw, y + 5, "NOT USED", PALETTE[DIM]);
            else for (int j = 0; j < 9; j++) screen.box(screen.ox + (CODE + v.left + v.to + 1) * screen.cw + 4 - std::abs(j - 4), y + 10 + j, 2, 1, PALETTE[AMBER]);
        }
        if (u->kind != Shape::PART || v.line != u->first || v.from || !step) continue;
        for (int i = 0; i < int(scenes.size()) && i < MARKS; i++) {
            const Shape::Unit& s = *scenes[size_t(i)];
            const int left = from + i * step + (step - size) / 2, top = y + (screen.ch - size) / 2;
            const bool in = s.has(u->name), now = s.name == scene && !stopped;
            const uint32_t light = PALETTE[now ? BRIGHT : in ? AMBER : DIM];
            if (in) screen.box(left, top, size, size, PALETTE[now ? BRIGHT : DIM]);
            else {
                screen.box(left, top, size, 1, light);
                screen.box(left, top + size - 1, size, 1, light);
                screen.box(left, top, 1, size, light);
                screen.box(left + size - 1, top, 1, size, light);
            }
            // Its first letter, and one more when another scene has the same
            const bool same = std::any_of(scenes.begin(), scenes.end(), [&](auto* o) { return o != &s && o->name[0] == s.name[0]; });
            const string label = !same ? s.name.substr(0, 1) : isdigit(static_cast<unsigned char>(s.name.back())) ? s.name.substr(0, 1) + s.name.back() : s.name.substr(0, 2);
            screen.small(left + (size - 8 * int(label.size())) / 2, top + (size - 16) / 2, label, in ? BACK : light, in);
        }
    }
}

// ---- holding a finger on something

// What is under a finger that was just put down.
inline void App::take(int x, int y) {
    grip = {};
    grip.since = now();
    grip.tile = y < STRIP + 46 ? tileAt(x, y) : -1;
    if (y < STRIP + 46) {
        if (grip.tile >= 0) { grip.kind = Grip::TILE; grip.name = tiles()[size_t(grip.tile)].scene; }
        return;
    }
    const int row = (y - screen.oy) / screen.ch, column = (x - screen.ox) / screen.cw, i = row - TOP + scroll;
    if (row < TOP || row >= codeBottom() || i < 0 || i >= int(layout.size()) || column < CODE) return;
    const Visual& v = layout[size_t(i)];
    const Shape::Unit* u = unitAt(v.line);
    if (!u || v.line != u->first || v.from || (markStep() && x >= marksLeft())) return;
    if (u->kind == Shape::PART && column <= CODE + int(u->name.size())) grip.kind = Grip::NAME;
    else if (u->kind == Shape::SOUND) grip.kind = Grip::HEAD;
    grip.name = u->name;
}

// After a while it is held, and what can be done comes up.
inline void App::hold() {
    if (grip.kind == Grip::NOTHING || !finger.down || finger.moved || now() < grip.since + HOLD) return;
    const Grip g = grip;
    grip = {};
    if (g.kind == Grip::TILE && g.name.empty()) return;
    knowsHold();
    const Shape::Kind kind = g.kind == Grip::TILE ? Shape::SCENE : g.kind == Grip::NAME ? Shape::PART : Shape::SOUND;
    const Shape::Unit* u = shape().find(kind, g.name);
    if (!u) return;
    finger.ours = false;
    menu = {kind, g.name, {}, 0, 0};
    std::vector<int> from;
    if (kind == Shape::SCENE) menu.items = {"copy", "edit", "remove"};
    else if (kind == Shape::PART) menu.items = {"copy", "sound", "keep", "remove"};
    else menu.items = {"open", "copy", "keep"};
    if (kind == Shape::SOUND && u->users.empty()) menu.items.push_back("remove");
    if (kind != Shape::SCENE && tidied(lines, from) != lines) menu.items.push_back("tidy");
    menu.x = std::clamp(finger.x - 60, 24, 736 - int(menu.items.size()) * MENU_W);
    menu.y = kind == Shape::SCENE ? STRIP + 54 : finger.y + 26;
    if (menu.y + MENU_H > screen.oy + codeBottom() * screen.ch) menu.y = finger.y - 34 - MENU_H;
}

inline void App::tapMenu(int x, int y) {
    const Menu m = menu;
    menu.items.clear();
    const int i = (x - m.x) / MENU_W;
    if (x < m.x || i >= int(m.items.size()) || y < m.y - 6 || y >= m.y + MENU_H + 6) return;
    const string what = m.items[size_t(i)];
    const Shape::Unit* u = shape().find(m.kind, m.name);
    if (!u) return;
    if (what == "copy") copyUnit(*u);
    else if (what == "remove") removeUnit(*u);
    else if (what == "tidy") tidyUp();
    else if (what == "keep") {
        line = u->first;
        col = 0;
        anchor.line = -1;
        keepIdea();
    }
    else if (what == "edit") {
        line = u->first;
        col = int(lines[size_t(line)].size());
        anchor.line = -1;
        lastEdit = 0;
        follow = true;
    } else openAt(u->first);
}

inline void App::openAt(int at) {
    headAt = at;
    scanning = false;
    wantSound = true;
}

inline void App::drawGrip() {
    auto label = [&](int x, int y, const string& s) {
        const int w = int(s.size()) * screen.cw + 20;
        screen.box(x, y, w, 32, PALETTE[BRIGHT]);
        for (size_t i = 0; i < s.size(); i++) screen.letter(x + 10 + int(i) * screen.cw, y + 2, char32_t(static_cast<unsigned char>(s[i])), BACK, true);
    };
    if (grip.kind == Grip::NAME && finger.moved) label(finger.x + 16, finger.y - 40, grip.name);
    if (menu.items.empty()) return;
    const int w = MENU_W * int(menu.items.size());
    screen.box(menu.x - 4, menu.y - 4, w + 8, MENU_H + 8, BACK);
    screen.box(menu.x, menu.y, w, MENU_H, PALETTE[AMBER]);
    for (int i = 0; i < int(menu.items.size()); i++) {
        const string& s = menu.items[size_t(i)];
        const int x = menu.x + i * MENU_W;
        if (i) screen.box(x, menu.y + 10, 2, MENU_H - 20, BACK);
        for (size_t k = 0; k < s.size(); k++)
            screen.letter(x + (MENU_W - int(s.size()) * screen.cw) / 2 + int(k) * screen.cw, menu.y + (MENU_H - screen.ch) / 2, char32_t(static_cast<unsigned char>(s[k])), BACK, true);
    }
}

// ---- on the page of a sound: whose it is

inline void App::drawWhose() {
    if (patch.name.empty()) return;
    const Shape::Unit* u = shape().find(Shape::SOUND, patch.name);
    std::vector<string> users = u ? u->users : std::vector<string>();
    if (!draft.part.empty()) users = {draft.part};
    if (users.empty()) { screen.text(LEFT, 2, U"no part plays this sound", DIM); return; }
    string first = users[0];
    if (std::find(users.begin(), users.end(), soundPart) != users.end()) first = soundPart;
    const Text name = decode(first);
    screen.text(LEFT, 2, name, BRIGHT, true);
    screen.text(LEFT + int(name.size()), 2, U" > sound", AMBER);
    if (users.size() < 2) return;
    Text also;
    for (const string& s : users) if (s != first) also += (also.empty() ? U"also in " : U", ") + decode(s);
    also.resize(std::min(also.size(), size_t(std::max(OWN - LEFT - int(name.size()) - 12, 0))));
    screen.text(LEFT + int(name.size()) + 10, 2, also, DIM);
    screen.text(OWN, 2, U"own copy", BRIGHT);
    corners([this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); }, screen.ox + OWN * screen.cw - 10, screen.oy + 2 * screen.ch, 8 * screen.cw + 20, screen.ch, 8, 2, PALETTE[AMBER]);
}

// A tap on that line.
inline void App::tapWhose(int column) {
    const Shape::Unit* u = shape().find(Shape::SOUND, patch.name);
    if (column < 20) { turnPage(0); return; }
    if (column < OWN - 1 || !u || u->users.size() < 2 || !draft.part.empty()) return;
    ownCopy(std::find(u->users.begin(), u->users.end(), soundPart) != u->users.end() ? soundPart : u->users[0]);
}
