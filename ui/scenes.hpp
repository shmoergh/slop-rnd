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
    std::map<string, Text> codes;
    for (const string& part : next->parts) codes[part] = next->known.count(part) ? next->known[part] : known[part];
    for (auto& p : silenced(codes, {})) cue.parts[p.first].muted = p.second;
    cueing = std::move(next);
    tellEffects();                             // before they are given out
    player.cue(std::move(cue));
    if (state == Player::SILENT || state == Player::STOPPED) enterScene();
}

// The bar has come: the sound has changed already.
inline void App::enterScene() {
    const std::unique_ptr<Cueing> c = std::move(cueing);
    away.clear();
    for (auto& p : playing) if (std::find(c->parts.begin(), c->parts.end(), p.first) == c->parts.end()) away.insert(p.first);
    for (const string& part : c->parts) {
        if (!playing.count(part)) {
            if (c->known.count(part)) known[part] = c->known[part];
            uses[part] = c->uses[part];
        }
        playing.emplace(part, false);
    }
    known["scene " + c->scene] = c->text;
    scene = c->scene;
    cameBack.clear();
    hush();
    since = player.bar();
}

// How far the way to the next scene is, from 0 to 1.
inline double App::cueAmount() const {
    const double due = player.cueDue();
    return due > 1e17 ? 0 : std::clamp((now() - cueing->since) / std::max(due - cueing->since, .01), 0.0, 1.0);
}
