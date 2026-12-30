// The page with the code: typing, touching and drawing it.

#pragma once

#include "app.hpp"

// ---- editing

// A knob goes back with the code it is in.
inline void App::undo(bool again) {
    if (trial) { if (!again) dropTrial(); return; }        // what is only being tried goes first
    if (!(again ? Editor::redo() : Editor::undo())) return;
    takePlaces();
    obeyWords();
    Block b;                                  // what the dials did is heard at once, so taking it back is too
    auto it = known.find("global");
    if (it != known.end() && it->second == dialed && globalBlock(b)) evaluate(dialed = blockText(b), true);
}

// Nobody has to wait for an animation: any key or touch ends it.
inline void App::skipAnimation() {
    intro = false;
    turnUntil = 0;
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
    if (leaving && c == 27 && !(s.size() > 1 && (s[1] == 'q' || s[1] == '\r'))) { if (leaving == ASKING) stay(); return s.size(); }
    if (sheet && (c != 27 || s.size() == 1)) { showSheet(false); if (c >= 32 || c == 27 || c == '\r') return 1; }
    if (c == 27) {
        if (s.size() == 1) {                                          // Escape alone
            if (page == FILES_PAGE && shelfKey(KeyPress::ESCAPE, 0)) {}
            else if (page == LIBRARY_PAGE) libraryKey(KeyPress::ESCAPE, 0);
            else if (offerKey(KeyPress::ESCAPE)) {}
            else if (!menu.items.empty()) menu.items.clear();
            else if (picking) picking = 0;
            else if (page == CODE_PAGE) leaveScene();
            else turnPage(0);
            return 1;
        }
        if (s[1] == '\r') { if (leaving) return key("\r") + 1; press(0); return 2; }                     // Alt+Enter
        if (s[1] == ' ') { press(2); return 2; }                      // and with other keys, the same as Ctrl
        if (s[1] == '.') { press(3); return 2; }
        if (s[1] == '>') { backToSafety(); return 2; }
        if (s[1] == 'm') { key("\x14"); return 2; }
        if (s[1] >= 'a' && s[1] <= 'z' && s[1] != 'h' && s[1] != 'i' && s[1] != 'j') { key(string(1, char(s[1] - 'a' + 1))); return 2; }
        if (s[1] != '[' && s[1] != 'O') return 2;
        size_t i = 2;
        if (i < s.size() && s[i] == '[') i++;                         // Linux console F1-F5
        while (i < s.size() && (s[i] < '@' || s[i] > '~')) i++;
        if (i >= s.size()) return s.size() > 16 ? s.size() : 0;
        string seq = s.substr(2, i - 1);
        static const std::map<string, int> F = {{"Q", 2}, {"R", 3}, {"S", 4}, {"12~", 2}, {"13~", 3}, {"14~", 4}, {"15~", 5}, {"17~", 6},
                                                {"18~", 7}, {"19~", 8}, {"20~", 9}, {"21~", 10}, {"23~", 11}, {"24~", 12}};
        auto f = F.find(seq);
        if (seq == "P" || seq == "11~" || seq == "[A") { toggleHelp(); return i + 1; }
        if (f != F.end()) {                                           // it never says when it is let go
            playKey(f->second, true, 0);
            if (keysDown.count(0)) keysDown[0].until = now() + 0.6;
            return i + 1;
        }
        if (page == LIBRARY_PAGE && (seq == "5~" || seq == "6~")) libraryKey(seq == "5~" ? KeyPress::PAGE_UP : KeyPress::PAGE_DOWN, 0);
        if ((page == FILES_PAGE || page == LIBRARY_PAGE) && seq.size() == 1) {
            static const std::map<string, int> ARROWS = {{"A", KeyPress::UP}, {"B", KeyPress::DOWN}, {"C", KeyPress::RIGHT}, {"D", KeyPress::LEFT}};
            if (ARROWS.count(seq)) page == FILES_PAGE ? shelfKey(ARROWS.at(seq), 0) : libraryKey(ARROWS.at(seq), 0);
        }
        if (page == FILES_PAGE && seq == "3~") shelfKey(KeyPress::DELETE, 0);
        if (page != CODE_PAGE) return i + 1;
        if ((seq == "A" || seq == "B") && offerKey(seq == "A" ? KeyPress::UP : KeyPress::DOWN)) return i + 1;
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
    if (leaving && c != 17) { leaveKey(c == '\r' || c == '\n' ? int(KeyPress::ENTER) : int(KeyPress::ESCAPE)); return 1; }
    switch (c) {
        case 17: askOff(); return 1;                                  // Ctrl+Q
        case 5: press(0); return 1;                                   // Ctrl+E
        case 2: if (page == CODE_PAGE) showPanel(!panelOn()); return 1; // Ctrl+B
        case 20: if (page == CODE_PAGE || (page == SOUND_PAGE && scanning)) press(1); return 1;           // Ctrl+T
        case 4: if (page == SOUND_PAGE) press(1); else if (page == CODE_PAGE && unitAt(line)) copyUnit(*unitAt(line)); return 1;   // Ctrl+D
        case 12: turnPage(page == LIBRARY_PAGE ? 0 : 4); return 1;     // Ctrl+L
        case 21: if (page == CODE_PAGE) tidyUp(); return 1;           // Ctrl+U
        case 15: turnPage(page != SOUND_PAGE); return 1;              // Ctrl+O
        case 14: turnPage(page == SOUND_PAGE && scanning ? 0 : 2); return 1;   // Ctrl+N
        case 6: turnPage(page == FILES_PAGE ? 0 : 3); return 1;       // Ctrl+F
        case 19: keepTake(); return 1;                                // Ctrl+S
        case 16: press(2); return 1;                                  // Ctrl+P
        case 11: keepIdea(); return 1;                                // Ctrl+K
        case 26: press(4); return 1;                                  // Ctrl+Z
        case 25: undo(true); return 1;                                // Ctrl+Y
        case 18: backToSafety(); return 1;                            // Ctrl+R
    }
    if (page == FILES_PAGE) {
        shelfKey(c == '\r' || c == '\n' ? KeyPress::ENTER : c == 8 || c == 127 ? KeyPress::BACKSPACE : 0, c >= 32 && c < 127 ? c : 0);
        return 1;
    }
    if (page == LIBRARY_PAGE) {
        libraryKey(c == '\r' || c == '\n' ? KeyPress::ENTER : c == 8 || c == 127 ? KeyPress::BACKSPACE : c == '\t' ? KeyPress::TAB : 0, c >= 32 && c < 127 ? c : 0);
        return 1;
    }
    if (page == SOUND_PAGE) return 1;                                 // nothing to type into
    switch (c) {
        case '\r': case '\n': if (!offerKey(KeyPress::ENTER)) newline(); return 1;
        case 8: case 127: typedBack(); return 1;
        case '\t': if (offerKey(KeyPress::TAB)) return 1; insert(U' '); insert(U' '); return 1;
        case 1: selectAll(); return 1;                                // Ctrl+A, C, X and V
        case 3: copy(); return 1;
        case 24: cut(); return 1;
        case 22: paste(); return 1;
    }
    if (c < 32) return 1;
    size_t length = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (s.size() < length) return 0;
    Text t = decode(s.substr(0, length));
    if (!t.empty()) typed(t[0]);
    return length;
}

// From a keyboard of its own, see keyboard.hpp.
inline void App::keyPressed(const KeyPress& k) {
    if (leaving > ASKING) return;
    if (const int f = k.function()) {
        if (!k.repeat && f > 1) playKey(f, k.down);
        else if (f == 1 && k.down && !k.repeat) toggleHelp();
        return;
    }
    if (!k.down) return;
    skipAnimation();
    if (sheet && !leaving && k.code) { if (k.repeat) return; showSheet(false); if (!k.ctrl) return; }
    if (k.ctrl && k.base == U'q') { if (!k.repeat) askOff(); return; }
    if (leaving && (k.repeat || leaveKey(k.sign ? int(KeyPress::ESCAPE) : k.code))) return;
    const bool enter = k.code == KeyPress::ENTER || k.code == KeyPress::PAD_ENTER, code = page == CODE_PAGE;
    if (k.ctrl) {
        const bool often = k.base == U'z' || k.base == U'y' || k.base == U'v';
        if (k.repeat && !often) return;
        if (enter || k.base == U'e') press(0);
        else if (k.code == KeyPress::SPACE || k.base == U'p') press(2);
        else if (k.base == U'.') { if (k.shift) backToSafety(); else press(3); }
        else if (k.base == U'k') keepIdea();
        else if (k.base == U'l') turnPage(page == LIBRARY_PAGE ? 0 : 4);
        else if (k.base == U'r') backToSafety();
        else if (k.base == U'z') { if (k.shift) undo(true); else press(4); }
        else if (k.base == U'y') undo(true);
        else if (k.base == U'o') turnPage(page != SOUND_PAGE);
        else if (k.base == U'f') turnPage(page == FILES_PAGE ? 0 : 3);
        else if (k.base == U's') keepTake();
        else if (k.base == U'n') turnPage(!code && scanning ? 0 : 2);
        else if (k.base == U'd' && page == SOUND_PAGE) press(1);
        else if (k.base == U'm' || k.base == U't') { if (code || (page == SOUND_PAGE && scanning)) press(1); }
        else if (!code) return;
        else if (k.base == U'b') showPanel(!panelOn());
        else if (k.base == U'd') { if (unitAt(line)) copyUnit(*unitAt(line)); }
        else if (k.base == U'u') tidyUp();
        else if (k.base == U'a') selectAll();
        else if (k.base == U'c') copy();
        else if (k.base == U'x') cut();
        else if (k.base == U'v') paste();
        return;
    }
    if (page == FILES_PAGE && shelfKey(k.repeat && enter ? 0 : enter ? int(KeyPress::ENTER) : k.code, k.sign)) return;
    if (page == LIBRARY_PAGE) { if (!(k.repeat && enter)) libraryKey(enter ? int(KeyPress::ENTER) : k.code, k.sign); return; }
    if (code && !k.shift && offerKey(enter ? int(KeyPress::ENTER) : k.code)) return;
    if (k.code == KeyPress::ESCAPE) {
        if (!menu.items.empty()) menu.items.clear();
        else if (picking) picking = 0;
        else if (!code) turnPage(0);
        else leaveScene();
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
        case KeyPress::BACKSPACE: typedBack(); return;
        case KeyPress::TAB: insert(U' '); insert(U' '); return;
    }
    if (enter) newline();
    else if (k.sign) typed(k.sign);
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
        if (!leaving) skipAnimation();
        if (leaving) { leaveFinger(); return; }
        if (finger.y < 64 && finger.x >= POWER_X - 6) { finger.fresh = finger.ours = false; askOff(); return; }
        if (sheet) { finger.fresh = finger.ours = false; showSheet(false); return; }
        bool tab = finger.y < 64 && column < TABS[1] + 9;
        if (!tab && finger.y >= 64 && row < BOARD && (page == FILES_PAGE || page == LIBRARY_PAGE || (page == SOUND_PAGE && scanning))) {
            finger.fresh = finger.ours = false;
            int kind = 0;
            while (kind < 4 && column >= KIND_AT[kind + 1] - 1) kind++;
            if (kind < 3) { turnPage(4); showKind(kind); }
            else turnPage(kind == 3 ? 2 : 3);
            return;
        }
        if (page == SOUND_PAGE && !scanning && !tab && finger.y >= 64 && row < BOARD) {
            finger.fresh = finger.ours = false;
            tapWhose(column);
            return;
        }
        if (page == CODE_PAGE && !menu.items.empty()) {
            finger.fresh = finger.ours = false;
            tapMenu(finger.x, finger.y);
            return;
        }
        if (tab || (page != CODE_PAGE && row >= buttonTop())) {
            finger.fresh = finger.ours = false;
            if (tab) turnPage(column < TABS[1] - 1 ? 0 : 4);
            else press(std::clamp((column - LEFT) / 11, 0, 4));
            return;
        }
    }
    if (leaving || sheet) { finger.ours = false; return; }
    if (page == FILES_PAGE) { shelfFinger(); return; }
    if (page == LIBRARY_PAGE) { libraryFinger(); return; }
    if (page == SOUND_PAGE) {
        if (scanning) scanFinger(row, column);
        else soundFinger(row, column);
        return;
    }
    if (finger.down && finger.fresh && offerTap(finger.x, finger.y)) { finger.fresh = finger.ours = false; return; }
    if (squareFinger()) return;
    if (finger.down && finger.fresh) {
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        fingerScroll = scroll;
        dragKnob = -1;
        take(finger.x, finger.y);
        if (finger.y < STRIP + 46) return;
        if (row >= buttonTop()) {           // act at once, not on release
            finger.ours = false;
            press(std::clamp((column - LEFT) / 11, 0, 4));
            return;
        }
        if (!panel && row >= knobTop() - 1 && row <= knobTop() + (view != HELP_VIEW || !panelOn()) && column >= PANEL_TABS - 6) {
            finger.ours = false;
            if (column < PANEL_TABS - 1) { showPanel(!panelOn()); return; }
            int tab = 0;
            while (tab < 4 && column >= panelTab(tab + 1) - 1) tab++;
            if (view != Panel(tab)) knobsSince = now();
            view = Panel(tab);
            showPanel(true);
            return;
        }
        if (!panel && row > knobTop() && view == MIXER_VIEW) { touchMixer(); return; }
        if (!panel && row > knobTop() && view == HELP_VIEW) { touchHelp(); return; }
        if (!panel && row > knobTop() && globalShown()) { touchGlobal(row, column); return; }
        if (!panel && row > knobTop() && view == KNOBS_VIEW) {
            heldKnob = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0) + 1;
            dragAmount = knobs.at(heldKnob);
            if (hasTestKnob() && connected(heldKnob)) chosenKnob = heldKnob;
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
            if (grip.kind != Grip::NAME || shape().all(Shape::SCENE).empty()) grip = {};
            if (heldKnob) lastEdit = 0;
            if (dragKnob >= 0) { lastEdit = 0; remember('k'); }
        }
        if (!finger.moved || grip.kind == Grip::NAME) return;       // a name is carried
        if (finger.y0 < STRIP + 46) return;
        if (heldKnob) {
            const std::vector<Job> all = jobs();
            if (std::any_of(all.begin(), all.end(), [&](const Job& j) { return j.knob == heldKnob; }))
                turnKnob(heldKnob, dragAmount + (finger.x - finger.x0) / 400.0);
            return;
        }
        if (dragKnob == MIX) turnMix();
        else if (dragKnob == DIP) turnDip(dragAmount + (finger.x - finger.x0) / 400.0);
        else if (dragKnob >= int(KNOBS.size())) turnGlobal(dragKnob - int(KNOBS.size()), dragAmount + (finger.x - finger.x0) / 400.0);
        else if (dragKnob >= 0) turn(dragKnob, dragAmount + (finger.x - finger.x0) / 400.0);
        else if ((finger.y0 - screen.oy) / screen.ch <= codeBottom()) {
            scroll = std::max(0, fingerScroll + (finger.y0 - finger.y) / screen.ch);
            follow = false;
        }
    } else if (!finger.down && heldKnob) {
        heldKnob = 0;
        finger.ours = false;
    } else if (!finger.down && finger.ours) {
        finger.ours = false;
        const Grip g = grip;
        grip = {};
        if (g.kind == Grip::NAME && finger.moved) {
            const int tile = tileAt(finger.x, finger.y);
            if (tile >= 0 && !tiles()[size_t(tile)].scene.empty()) carryTo(g.name, tiles()[size_t(tile)].scene);
            else say(U"pull " + decode(g.name) + U" onto a scene to put it in there");
            return;
        }
        if (finger.y0 < STRIP + 46) {
            if (g.kind != Grip::TILE) return;
            const Shape::Unit* u = shape().find(Shape::SCENE, g.name);
            if (g.name.empty()) newScene();
            else if (u) { goScene(u->first); tellHold(U"hold a scene for more: copy, edit, remove"); }
            return;
        }
        Block b;
        if (!finger.moved && dragKnob < 0 && row >= knobTop() && here(b) && !synthOf(lines[b.first]).empty()) wantSound = true;
        else if (!finger.moved && dragKnob < 0) {
            tap(row, column);
            if (g.kind == Grip::NAME) tellHold(U"hold a name for more: copy, sound, keep, remove");
        }
        if (dragKnob == MIX) runMix();
        dragKnob = -1;
    }
}

inline void App::press(int button) {
    pressed = button;
    pressedUntil = now() + 0.15;
    offered.all.clear();
    if (page == LIBRARY_PAGE && button != 2 && button != 3) {
        if (button == 0) {
            if (renaming) finishRenaming();
            else if (trial) takeTrial();
            else say(U"choose something first, and you hear it");
        } else if (button == 1) { if (ownIdea()) removeIdea(); else keepIdea(); }
        else if (trial) { dropTrial(); say(U"back to what was there"); }
        else undo();
        return;
    }
    if (page == FILES_PAGE && button != 2 && button != 3) {
        if (naming && button != 1) { if (button == 0) finishNaming(); naming = false; }
        else if (button == 0) bring(choice);
        else if (button == 1) keepTake();
        else takeBack();
        return;
    }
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
    Block b;
    if (button < 2 && !here(b)) return;
    if (button == 0) launch(line);
    else if (button == 1) toggle(line);
    else if (button == 2) playPause();
    else if (button == 3) stopAll();
    else undo();
}

// 0: the code, 1: the sound, 2: the scanner, 3: the files, 4: the library
inline void App::turnPage(int to) {
    showSheet(false);
    if (page == LIBRARY_PAGE) {
        if (to == 4) return;
        leaveLibrary();
    }
    if (to == 4) { openLibrary(); return; }
    if (page == FILES_PAGE) {
        if (to == 3) return;
        page = CODE_PAGE;
        naming = false;
        hintUntil = 0;
        follow = true;
        screen.uncover();
    }
    if (to == 3) {
        menu.items.clear();
        grip = {};
        closeSound();
        scanning = wantSound = allTakes = false;
        square = shelfScroll = 0;
        page = FILES_PAGE;
        listPieces();
        choice = {piece, 0};
        screen.uncover();
        return;
    }
    scanning = to == 2;
    picking = square = 0;
    menu.items.clear();
    grip = {};
    if (to && page == CODE_PAGE) wantSound = true;        // see draw()
    else if (to == 2) lookAtModule();
    else if (!to) { wantSound = false; closeSound(); }
}

inline void App::tap(int row, int column) {
    int i = row - TOP + scroll;
    if (row < TOP || row >= codeBottom() || layout.empty()) return;
    for (const Tip& t : tips)
        if (finger.x >= t.x && finger.x < t.x + t.w && finger.y >= t.y - 6 && finger.y < t.y + t.h + 6) { messages.erase(Text(t.block)); return; }
    const Visual v = layout[std::clamp(i, 0, int(layout.size()) - 1)];
    if (column < CODE) { toggle(v.line); return; }
    string part, scene;
    if (markAt(finger.x, finger.y, part, scene)) { toggleMark(part, scene); return; }
    if (v.head && i < int(layout.size())) { openAt(v.line); return; }
    line = v.line;
    col = std::clamp(v.from + column - CODE - v.left, 0, int(lines[line].size()));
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

// The line between the code and what is under it. A message stands on it for a while.
inline void App::closeCode() {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
    const int y = closingLine();
    if (!panel) {
        fill(0, y, 2 * screen.ox + screen.cols * screen.cw, screen.oy + (codeBottom() + 1) * screen.ch - y, BACK);
        fill(0, y, 2 * screen.ox + screen.cols * screen.cw, 2, PALETTE[DIM]);
        const int end = std::min(screen.oy + (knobTop() + 1) * screen.ch + 5, screen.oy + buttonTop() * screen.ch);
        hatch([this](int i, int j) { screen.behind(i, j, 1, 1, HATCH); }, 0, y + 2, 2 * screen.ox + screen.cols * screen.cw, end - y - 2);
    }
    if (now() >= hintUntil) return;
    const string says = upper(plain(hint)).substr(0, 92);
    plate(fill, small, screen.ox + LEFT * screen.cw, y - 8, says, PALETTE[AMBER]);
}

inline void App::arrange() {
    layout.clear();
    line = std::clamp(line, 0, int(lines.size()) - 1);
    for (int i = 0; i < int(lines.size()); i++) {
        if (hidden(i, line)) continue;
        const Shape::Unit* u = unitAt(i);
        const int size = int(lines[i].size()), left = u && u->tied && i <= u->last ? 2 : 0;
        // The first line of a sound is a heading, until there is something to do in its text
        if (u && u->kind == Shape::SOUND && i == u->first && line != i && !inSelection(i, 0) && (messages.empty() || !messages.count(blockText({u->first, u->last})))) {
            layout.push_back({i, 0, int(headingOf(*u).size()), left, true});
            continue;
        }
        const int full = codeWidth() - left, first = u && u->kind == Shape::PART && i == u->first && markStep() ? (marksLeft() - screen.ox) / screen.cw - CODE - 1 : full;
        for (int from = 0, width = first; from == 0 || from < size; from += width, width = full) {
            layout.push_back({i, from, std::min(from + width, size), left});
            if (size && from + width == size && line == i && col == size) layout.push_back({i, size, size, left});
        }
    }
}

inline void App::draw() {
    if (wantSound && !panel) openSound();
    const int side = leaving ? 6 : sheet ? 5 : page == CODE_PAGE ? 0 : page == LIBRARY_PAGE ? 1 : page == SOUND_PAGE ? 2 + scanning : 4;
    if (side != shownPage) { startTurn(side > shownPage); shownPage = side; }
    if (drawn < panelMoved + SLIDE) follow = true;
    if (playing.empty() || player.state() != Player::PAUSED) heldSince = 0;
    else if (!heldSince) heldSince = now();
    if (leaving) { drawLeaving(); screen.flush(false); return; }
    if (sheet) { drawSheet(); screen.flush(false); return; }
    if (page == LIBRARY_PAGE) {
        screen.clear();
        drawHeader();
        drawLibrary();
        drawButtons("");
        screen.flush(false);
        return;
    }
    if (page == FILES_PAGE) {
        screen.clear();
        drawHeader();
        drawShelf();
        drawButtons("");
        screen.flush(false);
        return;
    }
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
        // Show what is wrong with the block too, if it fits.
        Block b;
        auto wrong = blockAt(line, b) ? messages.find(blockText(b)) : messages.end();
        for (int i = 0; wrong != messages.end() && wrong->second.error && i < int(layout.size()); i++) {
            if (layout[size_t(i)].line != b.first + wrong->second.line || std::abs(i - cursorRow) > height - 4) continue;
            if (i + 2 >= scroll + height) scroll = i - height + 3;
            if (i < scroll) scroll = i;
            break;
        }
        if (cursorRow >= scroll + height) scroll = cursorRow - height + 1;
        if (cursorRow < scroll) scroll = cursorRow;
        follow = false;
    }
    pullAlong();
    scroll = std::clamp(scroll, 0, std::max(0, int(layout.size()) - height));

    screen.clear();
    drawHeader();
    drawStrip();

    std::map<std::pair<int, int>, Glow> glow;       // line and column
    for (const Light& l : lights) {
        int at, shift;
        if (l.start > drawn || l.end <= drawn || !locate(l, at, shift)) continue;
        Glow g = drawn < flashEnd(l) ? HIT : HELD;
        for (int c = l.from + shift; c < l.to + shift; c++) glow[{at, c}] = std::max(glow[{at, c}], g);
    }

    const Player::State state = player.state();
    Block current{-1, -1};
    bool inBlock = here(current);
    for (int r = 0; r < height + !panel && r + scroll < int(layout.size()); r++) {
        int i = r + scroll;
        // The one that is cut in half is never an empty one while there is more
        if (r == height) while (i + 1 < int(layout.size()) && blank(lines[size_t(layout[size_t(i)].line)])) i++;
        const Visual& v = layout[size_t(i)];
        int row = TOP + r;
        Block b;
        string part;
        Colour colour = AMBER;
        if (blockAt(v.line, b)) {
            part = partOf(blockText(b));
            auto it = playing.find(part);
            const string synth = synthOf(lines[b.first]);
            bool on = it != playing.end() && !it->second && state != Player::STOPPED;
            const string itsScene = sceneOf(lines[b.first]);
            if (!itsScene.empty()) on = (itsScene == scene && !playing.empty() && state != Player::STOPPED) || (cueing && cueing->scene == itsScene);
            colour = on || synths.count(synth) || nameOf(lines[b.first]).compare(0, 4, "key ") == 0 ? AMBER : DIM;
            if (inBlock && b.first == current.first) colour = BRIGHT;
        }
        const Shape::Unit* u = unitAt(v.line);
        if (u && u->kind == Shape::SOUND && u->users.empty() && colour != BRIGHT) colour = DIM;
        if (v.head) {                         // "sound of bass", with the name of the part
            const Text says = headingOf(*u);
            const int from = u->users.empty() ? 6 : 9, to = u->users.empty() ? v.to : int(std::min(says.find(U"  "), says.size()));
            for (int c = 0; c < v.to; c++) screen.put(CODE + v.left + c, row, says[size_t(c)], c >= from && c < to && !u->users.empty() ? BRIGHT : colour == DIM ? DIM : AMBER, c >= from && c < to);
            continue;
        }
        int name = !part.empty() && v.line == b.first ? int(part.size()) : 0;
        for (int c = v.from; c < v.to; c++) {
            auto it = glow.find({v.line, c});
            Glow g = it == glow.end() ? NONE : it->second;
            if (inSelection(v.line, c)) g = HIT;
            screen.put(CODE + v.left + c - v.from, row, lines[v.line][c], g || c < name ? BRIGHT : colour, c < name, false, g);
        }
    }
    int at = cursorRow - scroll;
    if (at >= 0 && at < height) {
        char32_t under = col < int(lines[line].size()) ? lines[line][col] : U' ';
        screen.put(CODE + layout[cursorRow].left + col - layout[cursorRow].from, TOP + at, under, BRIGHT, false, true);
    }

    if (panel) drawPanel();
    else drawKnobs(inBlock ? &current : nullptr);
    drawButtons(inBlock ? partOf(blockText(current)) : "");
    drawUnits();
    drawAround(inBlock ? &current : nullptr);
    drawTips(cursorRow);
    drawSquares();
    closeCode();
    drawOffers(cursorRow);
    drawGrip();
    sweep();
    screen.flush(false);
}
