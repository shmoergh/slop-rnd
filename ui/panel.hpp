// The panel under the code: the settings of a part, the eight knobs, or the
// programmed keys. And what those knobs and keys do.

#pragma once

#include "app.hpp"

// ---- knobs

// Every use of a knob in the code.
inline std::vector<App::Job> App::jobs(int from, int to) const {
    std::vector<Job> all;
    string part;
    size_t inScene = 0;                       // how far its parts are indented
    bool scene = false;
    for (int i = 0; i <= std::min(to, int(lines.size()) - 1); i++) {
        const Text& l = lines[i];
        if (l.empty()) continue;
        if (l[0] != U' ') {
            part = partOf(l);
            if (part.empty()) part = synthOf(l);
            if (part.empty() && nameOf(l) == "global") part = "global";
            scene = !sceneOf(l).empty();
            inScene = 0;
        }
        size_t word = std::min(l.find_first_not_of(U' '), l.size());
        if (scene && word && word < l.size() && l[word] != U'#') {
            if (!inScene) inScene = word;
            if (word == inScene) {             // the names of parts, and perhaps a setting after a colon
                part = plain(l.substr(word, l.find_first_of(U" :", word) - word));
                word = std::min(l.find(U':', word), l.size());
                word = std::min(l.find_first_not_of(U' ', std::min(word + 1, l.size())), l.size());
            }
        }
        if (i < from || part.empty() || l.find(U"knob") == Text::npos) continue;
        string s = plain(l);
        s.resize(Compiler::comment(s));
        KnobText k;
        if (!findKnob(s, k) || !k.wrong.empty()) continue;
        if (word >= s.size()) continue;
        all.push_back({k.knob, i, part, l[0] == U' ' ? s.substr(word, s.find(' ', word) - word) : "sound", k});
    }
    return all;
}

// Writes where a knob is after each of its uses. False when nothing changed.
inline bool App::writePlaces(int knob, bool undoable) {
    bool any = false;
    for (const Job& j : jobs()) {
        if (j.knob != knob) continue;
        const string value = writeNumber(j.text.range.value(knobs.at(knob)));
        if (j.text.placed && writeNumber(j.text.at) == value) continue;
        if (!any && undoable) remember('k');
        any = true;
        changed = now();
        Block b;
        if (!blockAt(j.line, b)) continue;
        const Text before = blockText(b), place = decode(" at " + value);
        lines[j.line].replace(j.text.from, j.text.to - j.text.from, place);
        if (line == j.line && col >= int(j.text.to)) col += int(place.size()) - int(j.text.to - j.text.from);
        else if (line == j.line && col > int(j.text.from)) col = int(j.text.from);
        // It is still the same code to everyone who keeps it.
        const Text after = blockText(b);
        auto m = messages.find(before);
        if (m != messages.end()) { Message old = m->second; messages.erase(m); messages[after] = old; }
        auto k = known.find(nameOf(before));
        if (k != known.end() && k->second == before) k->second = after;
        std::replace(waiting.begin(), waiting.end(), before, after);
    }
    return any;
}

// The other way: the knobs go where the code says they are.
inline void App::takePlaces(int from, int to) {
    std::set<int> done;
    for (const Job& j : jobs(from, to)) {
        if (!j.text.placed || done.count(j.knob) || writeNumber(j.text.range.value(knobs.at(j.knob))) == writeNumber(j.text.at)) continue;
        done.insert(j.knob);
        knobs.put(j.knob, j.text.range.place(j.text.at));
        player.turned(j.knob);
        writePlaces(j.knob, false);
    }
}

inline void App::turnKnob(int knob, double place) {
    knobs.put(knob, place);
    player.turned(knob);                       // the sound first, then the picture
    turnedAt[size_t(knob)] = now();
    writePlaces(knob, true);
    if (page == SOUND_PAGE)
        for (Module& m : patch.modules)
            for (Position& p : m.dials) if (p.knob == knob) p.value = p.range.value(knobs.at(knob));
}

// ---- keys

// The keys that have a job, and the line where it is written. The scenes get
// the first keys that are free.
inline std::map<int, App::KeyJob> App::programmed() {
    std::map<int, KeyJob> all;
    if (keyCache.size() > 200) keyCache.clear();
    auto read = [this](const Text& t) {
        auto it = keyCache.find(t);
        if (it != keyCache.end()) return it->second;
        std::shared_ptr<const Key> key;
        try { key = Compiler::compile(plainLines(t)).key; } catch (const Mistake&) {}
        return keyCache[t] = key;
    };
    std::set<string> placed;
    Block b;
    for (int i = 0; i < int(lines.size()); i++) {
        if (lines[i].compare(0, 4, U"key ") != 0 || !partOf(lines[i]).empty() || !blockAt(i, b)) continue;
        const auto key = read(blockText(b));
        if (key && key->action == "scene") placed.insert(key->part);
        all.emplace(key ? key->number : atoi(plain(lines[i].substr(4)).c_str()), KeyJob{key, i});
    }
    int free = 2;
    for (auto& s : sceneList()) {
        if (!placed.insert(s.first).second) continue;
        while (all.count(free)) free++;
        if (free > 12) break;
        all.emplace(free, KeyJob{read(decode("key " + std::to_string(free) + " scene " + s.first)), s.second});
    }
    return all;
}

// "as" is where to remember that it is down.
inline void App::playKey(int number, bool down, int as) {
    if (as < 0) as = number;
    if (!down) { letGo(as); return; }
    const auto all = programmed();
    auto it = all.find(number);
    const Text name = decode("F" + std::to_string(number));
    if (it == all.end()) { say(name + U" has no job yet. Write: " + decode("key " + std::to_string(number)) + U" mute kick"); return; }
    if (!it->second.key) { runBlock(it->second.line); say(U"there is a mistake in " + decode("key " + std::to_string(number))); return; }
    const Key& key = *it->second.key;
    letGo(as);
    keysDown[as] = {it->second.key, 1e18};
    Block b;
    if (!key.part.empty() && key.action != "type" && key.action != "tap" && key.action != "scene" && !findPart(key.part, b)) {
        say(U"there is no part called " + decode(key.part));
        return;
    }
    if (key.action == "mute") toggle(b.first);
    else if (key.action == "run") launch(b.first);
    else if (key.action == "scene") {
        const auto scenes = sceneList();
        auto s = std::find_if(scenes.begin(), scenes.end(), [&](auto& x) { return x.first == key.part; });
        if (s == scenes.end()) say(U"there is no scene called " + decode(key.part));
        else {
            if (trial) takeTrial();
            goScene(s->second);
        }
    }
    else if (key.action == "solo") solo(key.part);
    else if (key.action == "hold") player.hold(as, key.hold, key.part);
    else if (key.action == "tap") tapTempo();
    else if (key.action == "play") playPause();
    else if (key.action == "stop") stopAll();
    else if (key.action == "type" && page == CODE_PAGE) {
        const Text& l = lines[it->second.line];
        type(Text(l.substr(l.find(U" type ") + 6)));
    }
}

inline void App::letGo(int as) {
    keysDown.erase(as);
    player.release(as);
}

// Only this part, until it is asked for once more.
inline void App::solo(const string& part) {
    settle();
    if (soloPart == part) {
        for (auto& p : playing) if (beforeSolo.count(p.first)) player.mute(p.first, p.second = beforeSolo[p.first]);
        soloPart.clear();
        return;
    }
    if (soloPart.empty()) beforeSolo = playing;
    soloPart = part;
    if (!playing.count(part)) { Block b; if (findPart(part, b)) runBlock(b.first); }
    for (auto& p : playing) player.mute(p.first, p.second = p.first != part);
}

// The third tap sets the tempo, more make it finer. It is written in the code.
inline void App::tapTempo() {
    const double t = now();
    if (!taps.empty() && t - taps.back() > 2) taps.clear();
    taps.push_back(t);
    if (taps.size() > 9) taps.erase(taps.begin());
    if (taps.size() < 3) { say(U"tap on"); return; }
    const double bpm = std::clamp(std::round(60 * double(taps.size() - 1) / (t - taps.front())), 30.0, 300.0);
    if (bpm == player.tempo()) return;
    settle();
    player.tempo(bpm);
    remember('t');
    const Text value = decode(writeNumber(bpm));
    int at = 0;
    while (at < int(lines.size()) && lines[at].compare(0, 6, U"tempo ") != 0) at++;
    if (at < int(lines.size())) {
        const size_t from = std::min(lines[at].find_first_not_of(U' ', 6), lines[at].size());
        lines[at].replace(from, std::min(lines[at].find(U' ', from), lines[at].size()) - from, value);
        if (line == at) col = std::min(col, int(lines[at].size()));
    } else {
        at = 0;
        lines.insert(lines.begin(), {U"tempo " + value, U""});
        line += 2;
    }
    known["tempo"] = lines[at] + U"\n";
}

// ---- drawing

inline void App::showPanel(bool on) {
    if (on == panelOn()) return;
    settings["panel"] = on ? "on" : "off";
    saveSettings();
    follow = true;
}

inline void App::drawPanelTabs() {
    // Down to put it away, up to bring it back
    const int x = screen.ox + (PANEL_TABS - 4) * screen.cw, y = screen.oy + knobTop() * screen.ch + 9;
    for (int j = 0; j < 10; j++) for (int side : {-1, 1}) screen.box(x + 14 + side * (panelOn() ? 9 - j : j) - (side < 0), y + j, 3, 1, PALETTE[AMBER]);

    for (int i = 0; i < 5; i++) screen.text(panelTab(i), knobTop(), PANEL_NAMES[i], i == view && panelOn() ? BRIGHT : DIM, i == view && panelOn());
}

inline void App::drawKnobs(const Block* b) {
    const int top = knobTop();
    int from = LEFT;
    const string synth = b ? synthOf(lines[b->first]) : "";
    Text name = view == KNOBS_VIEW ? U"knobs" : view == KEYS_VIEW ? U"keys" : view == MIXER_VIEW ? U"mixer" : globalShown() ? U"global" : !b ? U"" : decode(synth.empty() ? partOf(blockText(*b)) : synth);
    if (name.empty() && b) name = decode(sceneOf(blockText(*b)));
    if (name.size() > 12) name.resize(12);
    if (!name.empty()) {
        screen.text(LEFT, top, name, BRIGHT, true);
        from += int(name.size()) + 1;
    }
    drawSoundLine(from, PANEL_TABS - 5);
    drawPanelTabs();
    if (!panelOn()) return;
    if (view == KNOBS_VIEW) { drawTurned(); return; }
    if (view == KEYS_VIEW) { drawProgrammed(); return; }
    if (view == MIXER_VIEW) { drawMixer(); return; }
    if (globalShown()) { drawGlobal(); return; }
    if (!synth.empty()) {
        screen.text(LEFT, top + 3, U"tap here to see its modules", AMBER);
        return;
    }
    for (int i = 0; i < int(KNOBS.size()); i++) {
        double in = part(drawn, knobsSince + i * 0.04, KNOBS_IN - 0.32);   // they rise one after another
        if (in == 0) continue;
        const Knob& knob = KNOBS[i];
        Setting s = !name.empty() ? find(*b, knob) : Setting{};
        int c = LEFT + i % 4 * 14, r = top + 2 + i / 4 * 3;
        screen.text(c, r, knob.label, s.present ? AMBER : DIM);
        Text value = !s.present ? U"" : s.number ? lines[s.line].substr(s.from, s.to - s.from) : U"…";
        if (value.size() > 5) value.resize(5);
        screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
        if (s.number) drawDial(c, r, knob.toAmount(s.value) * in, false, AMBER, shortNumber(knob.low), "", shortNumber(knob.high));
        else drawNoDial(c, r);
    }
}

inline void App::drawTurned() {
    const std::vector<Job> all = jobs();
    const int top = knobTop();
    if (all.empty()) {
        screen.text(LEFT, top + 2, U"No knob has a job yet. Pull a line from a square", AMBER);
        screen.text(LEFT, top + 3, U"to a word in the code, or write it:", AMBER);
        screen.text(LEFT + 2, top + 5, U"lpf knob 1 200 to 4000", BRIGHT);
        return;
    }
    for (int k = 1; k <= Knobs::COUNT; k++) {
        const int c = LEFT + (k - 1) % 4 * 14, r = top + 2 + (k - 1) / 4 * 3;
        const Job* first = nullptr;
        int more = -1;
        for (const Job& j : all) if (j.knob == k) { if (!first) first = &j; more++; }
        screen.put(c, r, char32_t('0' + k), first ? BRIGHT : DIM, first != nullptr, k == heldKnob || k == chosenKnob);
        if (!first) { drawNoDial(c, r); continue; }
        const Text value = decode(writeNumber(first->text.range.value(knobs.at(k))));
        Text word = decode(first->word);
        word.resize(std::min(word.size(), size_t(BAR - 3) - value.size()));
        screen.text(c + 2, r, word, AMBER);
        screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
        const string low = shortNumber(first->text.range.low), high = shortNumber(first->text.range.high), also = more ? "+" + std::to_string(more) : "";
        string part = upper(first->part);
        part.resize(std::min(part.size(), size_t(17) - low.size() - high.size() - also.size()));
        drawDial(c, r, knobs.at(k), false, AMBER, low, part + also, high);
    }
}

inline void App::drawProgrammed() {
    const auto all = programmed();
    for (int i = 0; i < 12; i++) {
        const int c = LEFT + i % 4 * 14, r = knobTop() + 2 + i / 4 * 2;
        if (i == 11) {                         // the last place is for the keyboard
            screen.text(c, r, U"keyboard", hasKeyboard() ? AMBER : DIM);
            auto it = settings.find("keyboard");
            screen.text(c + 9, r, decode(it == settings.end() ? "us" : it->second), hasKeyboard() ? BRIGHT : DIM);
            continue;
        }
        auto it = all.find(i + 2);
        const Text name = decode("F" + std::to_string(i + 2));
        screen.text(c, r, name, it == all.end() ? DIM : BRIGHT, it != all.end());
        if (it == all.end()) continue;
        const Text& l = lines[it->second.line];
        const string scene = sceneOf(l);
        Text what = !scene.empty() ? decode(scene) : l.substr(std::min(l.find_first_not_of(U"0123456789 ", 4), l.size()));
        const bool down = std::any_of(keysDown.begin(), keysDown.end(), [&](auto& d) { return d.second.key == it->second.key; });
        const int at = c + int(name.size()) + 1, room = BAR - int(name.size()) - 1;
        if (int(what.size()) <= room) {
            for (int x = 0; x < int(what.size()); x++) screen.put(at + x, r, what[size_t(x)], it->second.key ? AMBER : DIM, false, down);
            continue;
        }
        // A long one in small letters
        what.resize(std::min(what.size(), size_t(room * screen.cw / 8)));
        const int x = screen.ox + at * screen.cw, y = screen.oy + r * screen.ch + 7;
        const uint32_t colour = PALETTE[it->second.key ? AMBER : DIM];
        if (down) screen.box(x - 2, y - 1, int(what.size()) * 8 + 4, 18, colour);
        screen.small(x, y, encode(what), down ? BACK : colour, false);
    }
}
