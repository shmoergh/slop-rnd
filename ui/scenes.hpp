// Scenes: "scene drop" and under it the parts that play in it. Starting one
// changes who plays at the next bar, and what the scene does to them.

#pragma once

#include "app.hpp"

// "drop" for a line such as "scene drop", or nothing.
inline string App::sceneOf(const Text& t) {
    if (t.compare(0, 6, U"scene ") != 0 || !partOf(t).empty()) return "";
    const string l = plain(t);
    const size_t from = std::min(l.find_first_not_of(' ', 6), l.size());
    return l.substr(from, l.find_first_of(" :#", from) - from);
}

inline std::vector<std::pair<string, int>> App::sceneList() const {
    std::vector<std::pair<string, int>> all;
    for (int i = 0; i < int(lines.size()); i++) {
        const string name = sceneOf(lines[size_t(i)]);
        if (!name.empty()) all.push_back({name, i});
    }
    return all;
}

inline std::map<string, Change> App::changesOf(const Scene& s) {
    std::map<string, Change> all;
    for (const Scene::Part& p : s.parts) if (p.changes) all[p.name] = p.change;
    return all;
}

// By key or by touch. Its lines may not be on the screen, so what is wrong is said here too.
inline void App::goScene(int at) {
    launch(at);
    Block b;
    if (!blockAt(at, b)) return;
    auto m = messages.find(blockText(b));
    if (m != messages.end()) say(decode(sceneOf(lines[size_t(b.first)])) + U": " + m->second.text);
}

// Reads all that it needs now, so that nothing has to be done at the bar. Parts
// that play already stay as they are, the others are read from the code.
inline void App::startScene(const Text& t, const Program& p) {
    if (loading) { say(U"not while something is on its way"); return; }
    Message m{{}, true};
    auto wrong = [&](const Text& text, int line, int column) { if (m.text.empty()) m = {text, true, line, column}; };
    Block own;
    auto ready = [&](const std::set<string>& sounds) {        // synths that were never run
        for (const string& s : sounds) if (!synths.count(s) && findSynth(s, own)) evaluate(blockText(own));
    };
    ready(p.sounds);

    Cue cue;
    auto next = std::make_unique<Cueing>();
    for (const Scene::Part& part : p.scene->parts) {
        Block b;
        const auto was = known.find(part.name);
        const bool there = playing.count(part.name) && was != known.end();
        if (!there && !findPart(part.name, b)) { wrong(U"there is no part called " + decode(part.name), part.line, part.column); continue; }
        const Text code = there ? was->second : blockText(b);
        if (!there) messages.erase(code);
        try {
            const Program its = Compiler::compile(plainLines(code));
            if (part.changes) {                // too much for the player? Better to know now
                budget = 100000;
                try { part.change(its.pattern)({0, 16}); }
                catch (const TooMuch& e) { wrong(decode(e.what()), part.line, part.column); continue; }
            }
            if (!there) {
                ready(its.sounds);
                for (const string& s : its.sounds) if (!messages.count(code) && !synths.count(s) && !soundExists(s)) messages[code] = noSound(code, s);
                keepSent(code, part.name, ++runs);
                next->known[part.name] = code;
                next->uses[part.name].assign(its.sounds.begin(), its.sounds.end());
            }
            cue.parts[part.name] = {its.pattern, runs, false};
            next->parts.push_back(part.name);
        } catch (const Mistake& e) {
            messages[code] = {decode(e.text), true, e.line, e.column};
            wrong(U"there is a mistake in " + decode(part.name), part.line, part.column);
        } catch (const TooMuch& e) { messages[code] = {decode(e.what()), true}; wrong(decode(part.name) + U" is too much", part.line, part.column); }
    }
    for (const string& s : p.sounds) if (m.text.empty() && !synths.count(s) && !soundExists(s)) m = noSound(t, s);
    if (!m.text.empty()) messages[t] = m;
    if (cue.parts.empty()) return;

    cue.changes = changesOf(*p.scene);
    next->scene = p.scene->name;
    next->text = t;
    next->since = now();
    const Player::State state = playing.empty() ? Player::SILENT : player.state();
    player.cue(std::move(cue));
    cueing = std::move(next);
    if (state == Player::SILENT || state == Player::STOPPED) enterScene();
}

// The bar has come: the sound has changed already.
inline void App::enterScene() {
    const std::unique_ptr<Cueing> c = std::move(cueing);
    for (auto& p : playing) p.second = true;
    for (const string& part : c->parts) {
        if (!playing.count(part)) {
            if (c->known.count(part)) known[part] = c->known[part];
            uses[part] = c->uses[part];
        }
        playing[part] = false;
    }
    known["scene " + c->scene] = c->text;
    scene = c->scene;
    soloPart.clear();
    since = player.bar();
}

// ---- the pads: one for each scene

inline std::vector<App::Pad> App::pads() {
    std::vector<Pad> all;
    std::vector<std::pair<string, int>> scenes = sceneList();
    if (scenes.size() > 12) scenes.resize(12);
    const int rows = std::max(1, (int(scenes.size()) + 3) / 4), GAP = 8, HIGH = 164;
    const int high = std::min((HIGH - GAP * (rows - 1)) / rows, 78);
    const auto keys = programmed();
    for (int i = 0; i < int(scenes.size()); i++) {
        Pad p{scenes[size_t(i)].first, scenes[size_t(i)].second, 0, screen.ox + (LEFT + i % 4 * 14) * screen.cw - 8,
              screen.oy + (knobTop() + 2) * screen.ch - 10 + i / 4 * (high + GAP), 13 * screen.cw + 6, high};
        for (auto& k : keys) if (!p.key && k.second.key && k.second.key->action == "scene" && k.second.key->part == p.scene) p.key = k.first;
        all.push_back(p);
    }
    return all;
}

inline void App::tapPad(int x, int y) {
    for (const Pad& p : pads()) if (x >= p.x - 4 && x < p.x + p.w + 4 && y >= p.y - 4 && y < p.y + p.h + 4) { goScene(p.line); return; }
}

inline void App::drawPads() {
    const std::vector<Pad> all = pads();
    const int top = knobTop();
    if (all.empty()) {
        screen.text(LEFT, top + 2, U"No scenes yet. Write one, with the parts that", AMBER);
        screen.text(LEFT, top + 3, U"play in it, and it gets a pad here and a key:", AMBER);
        screen.text(LEFT + 2, top + 5, U"scene intro", BRIGHT);
        screen.text(LEFT + 4, top + 6, U"hats", BRIGHT);
        return;
    }
    const bool stopped = playing.empty() || player.state() == Player::STOPPED;
    for (const Pad& p : all) {
        const bool here = p.scene == scene && !stopped, next = cueing && cueing->scene == p.scene;
        const uint32_t ink = here ? BACK : PALETTE[next ? BRIGHT : AMBER], edge = here || next ? PALETTE[BRIGHT] : PALETTE[DIM];
        if (here) screen.box(p.x, p.y, p.w, p.h, PALETTE[AMBER]);
        else {
            screen.box(p.x, p.y, p.w, 1, edge);
            screen.box(p.x, p.y + p.h - 1, p.w, 1, edge);
            screen.box(p.x, p.y, 1, p.h, edge);
            screen.box(p.x + p.w - 1, p.y, 1, p.h, edge);
        }
        if (next) screen.box(p.x, p.y + p.h - 6, int(p.w * cueAmount()), 6, here ? BACK : PALETTE[BRIGHT]);
        const string key = p.key ? "F" + std::to_string(p.key) : "";
        const int room = p.w - 20 - (key.empty() ? 0 : 8 * int(key.size()) + 6), y = p.y + (p.h - screen.ch) / 2;
        if (int(p.scene.size()) * screen.cw <= room)
            for (size_t i = 0; i < p.scene.size(); i++) screen.letter(p.x + 10 + int(i) * screen.cw, y, char32_t(p.scene[i]), ink, here || next);
        else screen.small(p.x + 10, y + 7, p.scene.substr(0, size_t(room / 8)), ink, here);
        screen.small(p.x + p.w - 9 - 8 * int(key.size()), y + 7, key, here ? BACK : PALETTE[DIM], here);
    }
}

// How far the way to the next scene is, from 0 to 1.
inline double App::cueAmount() const {
    const double due = player.cueDue();
    return due > 1e17 ? 0 : std::clamp((now() - cueing->since) / std::max(due - cueing->since, .01), 0.0, 1.0);
}
