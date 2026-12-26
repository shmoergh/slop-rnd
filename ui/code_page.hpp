// The page with the code: typing, touching and drawing it.

#pragma once

#include "app.hpp"

// ---- editing

// A knob goes back with the code it is in.
inline void App::undo(bool again) {
    if (again ? Editor::redo() : Editor::undo()) takePlaces();
}

// Nobody has to wait for an animation: any key or touch ends it.
inline void App::skipAnimation() {
    intro = false;
    if (started && panel) foldAt = std::min(foldAt, now());
}

inline void App::keys() {
    char chunk[4096];
    ssize_t n = read(0, chunk, sizeof chunk);
    if (n <= 0) { quit = 1; return; }
    skipAnimation();
    keyBuffer.append(chunk, n);
    while (!keyBuffer.empty()) {
        size_t used = key(keyBuffer);
        if (!used) break;     // an incomplete sequence, wait for the rest
        keyBuffer.erase(0, used);
    }
}

inline size_t App::key(const string& s) {
    unsigned char c = s[0];
    if (c == 27) {
        if (s.size() == 1) {                                          // Escape alone
            if (picking) picking = 0;
            else closeSound();
            return 1;
        }
        if (s[1] == '\r') { press(0); return 2; }                     // Alt+Enter
        if (s[1] != '[' && s[1] != 'O') return 2;
        size_t i = 2;
        if (i < s.size() && s[i] == '[') i++;                         // Linux console F1-F5
        while (i < s.size() && (s[i] < '@' || s[i] > '~')) i++;
        if (i >= s.size()) return s.size() > 16 ? s.size() : 0;
        string seq = s.substr(2, i - 1);
        static const std::map<string, int> F = {{"Q", 2}, {"R", 3}, {"S", 4}, {"12~", 2}, {"13~", 3}, {"14~", 4}, {"15~", 5}, {"17~", 6},
                                                {"18~", 7}, {"19~", 8}, {"20~", 9}, {"21~", 10}, {"23~", 11}, {"24~", 12}};
        auto f = F.find(seq);
        if (f != F.end()) {                                           // it never says when it is let go
            playKey(f->second, true, 0);
            if (keysDown.count(0)) keysDown[0].until = now() + 0.6;
            return i + 1;
        }
        if (page == SOUND_PAGE) return i + 1;
        const bool extend = seq.compare(0, 3, "1;2") == 0;            // with shift
        if (extend) seq.erase(0, 3);
        if (seq == "A") move(-1, 0, extend);
        else if (seq == "B") move(1, 0, extend);
        else if (seq == "C") move(0, 1, extend);
        else if (seq == "D") move(0, -1, extend);
        else if (seq == "H" || seq == "1~") home(extend);
        else if (seq == "F" || seq == "4~") end(extend);
        else if (seq == "5~") move(-15, 0);
        else if (seq == "6~") move(15, 0);
        else if (seq == "3~") forwardDelete();
        return i + 1;
    }
    switch (c) {
        case 5: press(0); return 1;                                   // Ctrl+E
        case 20: if (page == CODE_PAGE) press(1); return 1;           // Ctrl+T
        case 4: if (page == SOUND_PAGE) press(1); return 1;           // Ctrl+D
        case 15: turnPage(page == CODE_PAGE); return 1;               // Ctrl+O
        case 14: turnPage(page == SOUND_PAGE && scanning ? 0 : 2); return 1;   // Ctrl+N
        case 16: press(2); return 1;                                  // Ctrl+P
        case 11: press(3); return 1;                                  // Ctrl+K
        case 26: press(4); return 1;                                  // Ctrl+Z
        case 25: undo(true); return 1;                                // Ctrl+Y
        case 18: backToSafety(); return 1;                            // Ctrl+R
    }
    if (page == SOUND_PAGE) return 1;                                 // nothing to type into
    switch (c) {
        case '\r': case '\n': newline(); return 1;
        case 8: case 127: backspace(); return 1;
        case '\t': insert(U' '); insert(U' '); return 1;
        case 1: selectAll(); return 1;                                // Ctrl+A, C, X and V
        case 3: copy(); return 1;
        case 24: cut(); return 1;
        case 22: paste(); return 1;
    }
    if (c < 32) return 1;
    size_t length = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (s.size() < length) return 0;
    Text t = decode(s.substr(0, length));
    if (!t.empty()) insert(t[0]);
    return length;
}

// From a keyboard of its own, see keyboard.hpp.
inline void App::keyPressed(const KeyPress& k) {
    if (const int f = k.function()) {
        if (!k.repeat && f > 1) playKey(f, k.down);
        else if (f == 1 && k.down && !k.repeat) say(U"help for each word comes with the first mission");
        return;
    }
    if (!k.down) return;
    skipAnimation();
    const bool enter = k.code == KeyPress::ENTER || k.code == KeyPress::PAD_ENTER, code = page == CODE_PAGE;
    if (k.ctrl) {
        const bool often = k.base == U'z' || k.base == U'y' || k.base == U'v';
        if (k.repeat && !often) return;
        if (enter || k.base == U'e') press(0);
        else if (k.code == KeyPress::SPACE || k.base == U'p') press(2);
        else if (k.base == U'.') { if (k.shift) backToSafety(); else press(3); }
        else if (k.base == U'k') press(3);
        else if (k.base == U'r') backToSafety();
        else if (k.base == U'z') { if (k.shift) undo(true); else press(4); }
        else if (k.base == U'y') undo(true);
        else if (k.base == U'o') turnPage(code);
        else if (k.base == U'n') turnPage(!code && scanning ? 0 : 2);
        else if (k.base == U'd' && !code) press(1);
        else if (!code) return;
        else if (k.base == U'm' || k.base == U't') press(1);
        else if (k.base == U'a') selectAll();
        else if (k.base == U'c') copy();
        else if (k.base == U'x') cut();
        else if (k.base == U'v') paste();
        return;
    }
    if (k.code == KeyPress::ESCAPE) {
        if (picking) picking = 0;
        else if (!code) closeSound();
        else anchor.line = -1;
        return;
    }
    if (!code) {
        if (enter && !k.repeat) press(0);
        return;
    }
    switch (k.code) {
        case KeyPress::UP: move(-1, 0, k.shift); return;
        case KeyPress::DOWN: move(1, 0, k.shift); return;
        case KeyPress::LEFT: move(0, -1, k.shift); return;
        case KeyPress::RIGHT: move(0, 1, k.shift); return;
        case KeyPress::PAGE_UP: move(-15, 0, k.shift); return;
        case KeyPress::PAGE_DOWN: move(15, 0, k.shift); return;
        case KeyPress::HOME: home(k.shift); return;
        case KeyPress::END: end(k.shift); return;
        case KeyPress::DELETE: forwardDelete(); return;
        case KeyPress::BACKSPACE: backspace(); return;
        case KeyPress::TAB: insert(U' '); insert(U' '); return;
    }
    if (enter) newline();
    else if (k.sign) insert(k.sign);
}

// ---- touch

inline void App::touched() {
    input_event events[64];
    ssize_t n;
    while ((n = read(touch, events, sizeof events)) > 0)
        for (size_t i = 0; i < n / sizeof(input_event); i++) {
            const input_event& e = events[i];
            if (e.type == EV_KEY && e.code == BTN_TOUCH) {
                finger.down = e.value;
                finger.fresh = e.value;
            } else if (e.type == EV_ABS && e.code == ABS_X) finger.x = e.value * 800 / (touchMaxX + 1);
            else if (e.type == EV_ABS && e.code == ABS_Y) finger.y = e.value * 1280 / (touchMaxY + 1);
            else if (e.type == EV_SYN && e.code == SYN_REPORT) fingerFrame();
        }
}

inline void App::fingerFrame() {
    int row = (finger.y - screen.oy) / screen.ch, column = (finger.x - screen.ox) / screen.cw;
    if (finger.down && finger.fresh) {
        skipAnimation();
        bool tab = row < BOARD && column >= 8 && column < 31;
        if (tab || (page == SOUND_PAGE && row >= buttonTop())) {
            finger.fresh = finger.ours = false;
            if (tab) turnPage(column < 15 ? 0 : column < 23 ? 1 : 2);
            else press(std::clamp((column - LEFT) / 11, 0, 4));
            return;
        }
    }
    if (page == SOUND_PAGE) {
        if (scanning) scanFinger(row, column);
        else soundFinger(row, column);
        return;
    }
    if (finger.down && finger.fresh) {
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        fingerScroll = scroll;
        dragKnob = -1;
        if (row >= buttonTop()) {           // act at once, not on release
            finger.ours = false;
            press(std::clamp((column - LEFT) / 11, 0, 4));
            return;
        }
        if (!panel && row >= knobTop() - 1 && row <= knobTop() + 1 && column >= 34) {
            finger.ours = false;
            view = column < 41 ? PART : column < 49 ? KNOBS_VIEW : KEYS_VIEW;
            return;
        }
        if (!panel && row > knobTop() && view == KEYS_VIEW) {
            const int slot = std::clamp((column - LEFT) / 14, 0, 3) + std::clamp((row - knobTop() - 2) / 2, 0, 2) * 4;
            finger.ours = false;
            touchedKey = slot + 2;
            if (slot == 11) nextLayout();
            else playKey(touchedKey, true);
            return;
        }
        if (!panel && row > knobTop() && view == KNOBS_VIEW) {
            heldKnob = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0) + 1;
            dragAmount = knobs.at(heldKnob);
            return;
        }
        Block b;
        if (!panel && row > knobTop() && blockAt(line, b) && !partOf(blockText(b)).empty()) {
            int k = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0);
            Setting s = find(b, KNOBS[k]);
            if (!s.present || s.number) {
                dragKnob = k;
                dragAmount = KNOBS[k].toAmount(s.present ? s.value : KNOBS[k].preset);
            }
        }
    } else if (finger.down && finger.ours) {
        if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14 && !finger.moved) {
            finger.moved = true;
            if (heldKnob) lastEdit = 0;
            if (dragKnob >= 0) { lastEdit = 0; remember('k'); }
        }
        if (!finger.moved) return;
        if (heldKnob) {
            const std::vector<Job> all = jobs();
            if (std::any_of(all.begin(), all.end(), [&](const Job& j) { return j.knob == heldKnob; }))
                turnKnob(heldKnob, dragAmount + (finger.x - finger.x0) / 400.0);
            return;
        }
        if (dragKnob >= 0) turn(dragKnob, dragAmount + (finger.x - finger.x0) / 400.0);
        else if ((finger.y0 - screen.oy) / screen.ch < codeBottom()) {
            scroll = std::max(0, fingerScroll + (finger.y0 - finger.y) / screen.ch);
            follow = false;
        }
    } else if (!finger.down && touchedKey) {
        playKey(touchedKey, false);
        touchedKey = 0;
    } else if (!finger.down && heldKnob) {
        heldKnob = 0;
        finger.ours = false;
    } else if (!finger.down && finger.ours) {
        finger.ours = false;
        Block b;
        if (!finger.moved && row >= knobTop() && blockAt(line, b) && !synthOf(lines[b.first]).empty()) wantSound = true;
        else if (!finger.moved && dragKnob < 0) tap(row, column);
        dragKnob = -1;
    }
}

inline void App::press(int button) {
    pressed = button;
    pressedUntil = now() + 0.15;
    if (page == SOUND_PAGE && button != 2 && button != 3) {
        if (button == 0) { if (scanning) tryOut(pieceFrom(), pieceTo()); else strike(); }
        else if (button == 1 && scanning) {
            Block b;
            if (findPart(playingPart(), b)) toggle(b.first);
            else say(U"no part plays this yet");
        } else if (button == 1) removeModule();
        else {
            const string name = patch.name;
            const Draft was = draft.part.empty() ? origin : draft;
            const bool open = !draft.part.empty();
            picking = 0;
            undo();
            std::vector<string> left = synthNames();
            Block b;
            if (open || !findSynth(name, b)) {            // back to what the part played before
                Draft back = was;                         // it may have had another sample
                if (findPart(was.part, b)) {
                    const std::vector<Draft> all = draftsOf(b);
                    if (!all.empty() && std::none_of(all.begin(), all.end(), [&](const Draft& d) { return d.sound == was.sound && d.n == was.n; })) back = all[0];
                    if (all.empty()) back = {};
                } else back = {};
                if (!back.part.empty() && showDraft(back)) {
                    if (playing.count(was.part) && findPart(was.part, b)) evaluate(blockText(b));
                } else {
                    patch = Patch{};
                    draft = {};
                    if (!left.empty()) showSynth(left[0]);
                }
            } else showSynth(name);
            if (page == SOUND_PAGE && draft.part.empty()) runSynth();
        }
        return;
    }
    if (button == 0) runBlock(line);
    else if (button == 1) toggle(line);
    else if (button == 2) playPause();
    else if (button == 3) stopAll();
    else undo();
}

// 0: the code, 1: the sound, 2: the scanner
inline void App::turnPage(int to) {
    scanning = to == 2;
    picking = 0;
    if (to && page == CODE_PAGE) wantSound = true;        // see draw()
    else if (to == 2) lookAtModule();
    else if (!to) { wantSound = false; closeSound(); }
}

inline void App::tap(int row, int column) {
    int i = row - TOP + scroll;
    if (row < TOP || row >= codeBottom() || layout.empty()) return;
    const Visual& v = layout[std::clamp(i, 0, int(layout.size()) - 1)];
    if (v.line < 0) return;
    if (column < CODE) { toggle(v.line); return; }
    line = v.line;
    col = std::clamp(v.from + column - CODE, 0, int(lines[line].size()));
    lastEdit = 0;
    anchor.line = -1;
}

// Writes a knob's value into the code, and plays it if the part is on.
inline void App::turn(int k, double amount) {
    Block b;
    if (!blockAt(line, b)) return;
    const Knob& knob = KNOBS[k];
    Text value = knob.format(knob.toValue(std::clamp(amount, 0.0, 1.0)));
    Setting s = find(b, knob);
    if (s.number) {
        if (lines[s.line].substr(s.from, s.to - s.from) == value) return;
        lines[s.line].replace(s.from, s.to - s.from, value);
        if (line == s.line && col > s.from) col = s.from + int(value.size());
    } else if (!s.present) {
        lines.insert(lines.begin() + b.last + 1, Text(indentOf(b), U' ') + knob.names[0] + U" " + value);
    }
    changed = now();
    if (playing.count(partOf(blockText(b)))) dirtyKnob = true;
}

inline void App::runKnob() {
    dirtyKnob = false;
    lastKnobRun = now();
    if (page == SOUND_PAGE) runSynth();
    else runBlock(line);
}

// ---- drawing

inline void App::arrange() {
    layout.clear();
    int width = codeWidth();
    for (int i = 0; i < int(lines.size()); i++) {
        int size = int(lines[i].size());
        for (int from = 0; from == 0 || from < size; from += width)
            layout.push_back({i, from, std::min(from + width, size), 0, {}, false});
        if (size && size % width == 0 && line == i && col == size) layout.push_back({i, size, size, 0, {}, false});
        Block b;
        if (blockAt(i, b) && i <= b.last) {
            auto it = messages.find(blockText(b));
            if (it == messages.end() || i != (it->second.line < 0 ? b.last : std::min(b.first + it->second.line, b.last))) continue;
            int part = 0;
            for (const Text& t : it->second.lines) {
                for (size_t at = 0; at < t.size() && part < 6;) {
                    size_t size = std::min(t.size() - at, size_t(width - 2));
                    size_t space = t.rfind(U' ', at + size);
                    if (at + size < t.size() && space != Text::npos && space > at) size = space - at + 1;
                    size = std::min(size, size_t(width - 1));
                    layout.push_back({-1, 0, 0, part++, t.substr(at, size), it->second.error});
                    at += size;
                }
            }
        }
    }
}

inline void App::draw() {
    if (wantSound && !panel) openSound();
    if (page == SOUND_PAGE) {
        screen.clear();
        drawHeader();
        if (scanning) {
            if (!board.width) board.resize(screen.cols * screen.cw, BOARD_ROWS * screen.ch);
            drawScan();
        } else drawSound();
        drawButtons(scanning ? playingPart() : "");
        screen.flush(false);
        return;
    }
    arrange();
    int height = codeBottom() - TOP, cursorRow = 0;
    for (int i = 0; i < int(layout.size()); i++)
        if (layout[i].line == line && col >= layout[i].from) cursorRow = i;
    if (follow) {
        // Show the messages under the block too, if they fit.
        int bottom = cursorRow;
        Block b;
        if (blockAt(line, b))
            for (int i = cursorRow + 1; i < int(layout.size()) && layout[i].line <= b.last && i < cursorRow + height; i++)
                if (layout[i].line < 0) bottom = i;
        if (bottom >= scroll + height) scroll = bottom - height + 1;
        if (cursorRow < scroll) scroll = cursorRow;
        follow = false;
    }
    scroll = std::clamp(scroll, 0, std::max(0, int(layout.size()) - height));

    screen.clear();
    drawHeader();

    std::map<std::pair<int, int>, Glow> glow;       // line and column
    for (const Light& l : lights) {
        int at, shift;
        if (l.start > drawn || l.end <= drawn || !locate(l, at, shift)) continue;
        Glow g = drawn < flashEnd(l) ? HIT : HELD;
        for (int c = l.from + shift; c < l.to + shift; c++) glow[{at, c}] = std::max(glow[{at, c}], g);
    }

    const Player::State state = player.state();
    Block current{-1, -1};
    bool inBlock = blockAt(line, current);
    for (int r = 0; r < height && r + scroll < int(layout.size()); r++) {
        const Visual& v = layout[r + scroll];
        int row = TOP + r;
        if (v.line < 0) {
            if (v.message == 0) screen.put(LEFT, row, v.error ? U'!' : U'=', BRIGHT, true, v.error);
            screen.text(CODE + 2, row, v.text, v.error ? BRIGHT : AMBER);
            continue;
        }
        Block b;
        string part;
        Colour colour = AMBER;
        if (blockAt(v.line, b)) {
            part = partOf(blockText(b));
            auto it = playing.find(part);
            const string synth = synthOf(lines[b.first]);
            bool on = it != playing.end() && !it->second && state != Player::STOPPED;
            colour = on || synths.count(synth) || nameOf(lines[b.first]).compare(0, 4, "key ") == 0 ? AMBER : DIM;
            if (inBlock && b.first == current.first) colour = BRIGHT;
            if (on && v.line == b.first && v.from == 0) screen.put(LEFT, row, U'●', colour);
        }
        int name = !part.empty() && v.line == b.first ? int(part.size()) : 0;
        for (int c = v.from; c < v.to; c++) {
            auto it = glow.find({v.line, c});
            Glow g = it == glow.end() ? NONE : it->second;
            if (inSelection(v.line, c)) g = HIT;
            screen.put(CODE + c - v.from, row, lines[v.line][c], g ? BRIGHT : colour, c < name, false, g);
        }
    }
    int at = cursorRow - scroll;
    if (at >= 0 && at < height) {
        char32_t under = col < int(lines[line].size()) ? lines[line][col] : U' ';
        screen.put(CODE + col - layout[cursorRow].from, TOP + at, under, BRIGHT, false, true);
    }

    if (panel) drawPanel();
    else drawKnobs(inBlock ? &current : nullptr);
    if (now() < hintUntil) screen.text(LEFT, knobTop() - 1, hint, AMBER);
    drawButtons(inBlock ? partOf(blockText(current)) : "");
    sweep();
    screen.flush(false);
}

inline void App::drawHeader() {
    screen.text(LEFT, 1, U"slop2", BRIGHT, true);
    Text status;
    if (!started) status = U"starting";
    else {
        char s[64], load[32] = "no audio";
        if (cpuTime > now() - 4) snprintf(load, sizeof load, "cpu %.0f%%", cpu);
        snprintf(s, sizeof s, "%g bpm  %s", std::round(player.tempo() * 10) / 10, load);
        status = decode(s);
        const Player::State state = playing.empty() ? Player::SILENT : player.state();
        if (state != Player::SILENT) {        // where the music is, in place of nothing
            snprintf(s, sizeof s, state == Player::PLAYING ? "bar %d" : state == Player::PAUSED ? "paused" : "stopped", int(player.bar()) + 1);
            if (state != Player::PLAYING || status.size() + strlen(s) > 24) status = status.substr(0, status.find(U"  "));
            screen.text(screen.cols - 4 - int(status.size() + strlen(s)), 1, decode(s), state == Player::PLAYING ? DIM : BRIGHT);
        }
    }
    screen.text(screen.cols - 2 - int(status.size()), 1, status, DIM);
    const Text tabs[] = {U"code", U"sound", U"scan"};
    const int here = page == CODE_PAGE ? 0 : scanning ? 2 : 1;
    for (int i = 0, at = 10; i < 3; at += int(tabs[i++].size()) + 3) {
        screen.text(at, 1, tabs[i], i == here ? BRIGHT : DIM, i == here);
        for (int c = 0; i == here && c < int(tabs[i].size()); c++) screen.put(at + c, 2, U'━', BRIGHT);
    }
}

inline void App::drawButtons(const string& part) {
    auto it = playing.find(part);
    bool muted = it != playing.end() && it->second;
    const bool sound = page == SOUND_PAGE, scan = sound && scanning;
    const bool own = hasKeyboard();           // a terminal can't send all of them
    const Player::State state = player.state();
    const Text names[] = {sound ? U"try" : U"run", scan ? it == playing.end() ? U"start" : muted ? U"unmute" : U"mute" : sound ? U"remove" : muted ? U"unmute" : U"mute",
                          state == Player::PLAYING && !playing.empty() ? U"pause" : U"play", U"stop", U"undo"};
    const Text keys[] = {own ? U"^enter" : U"^E", sound && !scan ? U"^D" : own && !sound ? U"^M" : U"^T", own ? U"^space" : U"^P", own ? U"^." : U"^K", U"^Z"};
    for (int i = 0; i < 5; i++) {
        int c = LEFT + i * 11, row = screen.rows - 2;
        bool lit = i == pressed && now() < pressedUntil;
        Text label = names[i];
        if (lit) label.resize(8, U' ');
        for (char32_t ch : label) screen.put(c++, row, ch, lit ? BRIGHT : AMBER, false, lit);
        screen.text(LEFT + i * 11, row + 1, keys[i], DIM);
    }
}

