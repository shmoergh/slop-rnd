// The files page: the pieces on the card and the takes of each. Loading one
// brings it in at the next bar. What was there is kept as a take before that.

#pragma once

#include "app.hpp"

// ---- which piece is open

// The one that was open last, or the file it was started with.
inline void App::findPiece() {
    const size_t slash = file.rfind('/');
    shelf.folder = slash == string::npos ? "." : file.substr(0, slash);
    piece = file.substr(slash == string::npos ? 0 : slash + 1);
    if (piece.size() > 5 && piece.compare(piece.size() - 5, 5, ".slop") == 0) piece.resize(piece.size() - 5);
    const string last = shelf.opened();
    if (last.empty()) return;
    piece = last;
    file = shelf.path(piece);
}

inline void App::listPieces() {
    pieceList = shelf.pieces();
    auto it = std::find_if(pieceList.begin(), pieceList.end(), [&](const Shelf::Piece& p) { return p.name == piece; });
    if (it == pieceList.end()) pieceList.insert(pieceList.begin(), {piece, 0, "", shelf.takes(piece)});     // not written yet
    else std::rotate(pieceList.begin(), it, it + 1);
    pieceList[0].code = codeText();
}

// ---- keeping and loading

inline void App::keepTake() {
    if (dirtyKnob) runKnob();
    const size_t before = shelf.takes(piece).size();
    const int number = shelf.keep(piece, codeText(), left(), scene);
    if (!number) { say(U"the card can't be written"); return; }
    say(shelf.takes(piece).size() > before ? U"kept as take " + decode(std::to_string(number)) : U"nothing changed since take " + decode(std::to_string(number)));
    if (page != FILES_PAGE) return;
    listPieces();
    choice = {piece, 0};
}

inline void App::bring(const Choice& c) {
    if (c.piece == piece && !c.take) { say(U"that is what is open. Pick a take, or another piece"); return; }
    const string path = c.take ? shelf.path(c.piece, c.take) : shelf.path(c.piece);
    if (!Shelf::there(path)) { say(U"it is not there any more"); listPieces(); choice = {piece, 0}; return; }
    Playing state;
    string itsScene;
    string code = Shelf::read(path);
    if (c.take) code = Shelf::open(code, state, &itsScene);
    else {                                    // it comes back as it was left, muted parts too
        const std::vector<Shelf::Take> all = shelf.takes(c.piece);
        for (auto t = all.rbegin(); t != all.rend(); ++t) if (t->code == code) { state = t->playing; itsScene = t->scene; break; }
    }
    arriveWith(c.piece, code, state, itsScene, c.take ? "take " + std::to_string(c.take) : c.piece);
}

inline void App::newPiece() {
    char tempo[32];
    snprintf(tempo, sizeof tempo, "%g", std::round(player.tempo() * 10) / 10);
    const string name = shelf.freshName();
    arriveWith(name, "tempo " + string(tempo) + "\nscale a minor\n\nkick: bd*4\n", {}, "", name);
}

// Undo on this page: what is on its way does not come, or what was there comes back.
inline void App::takeBack() {
    if (!removed.empty() && !loading) {
        say(Shelf::putBack(removed) ? U"it is back" : U"that didn't work, it is in the folder \"removed\"");
        removed.clear();
        listPieces();
        return;
    }
    if (loading && player.cancel()) { loading.reset(); say(U"it stays as it is"); return; }
    if (loading) return;                      // too late, its first notes are sent
    if (!before) { say(U"nothing was loaded yet"); return; }
    const Before b = *before;
    arriveWith(b.piece, b.code, b.playing, b.scene, b.piece == piece ? "what was there" : b.piece);
}

// Reads all of it now, so that nothing has to be done at the bar. "state" says
// which parts play. Without any, that is the first scene, or all of them.
inline void App::arriveWith(const string& name, const string& code, Playing state, string itsScene, const string& label) {
    if (trial) takeTrial();
    removed.clear();
    if (dirtyKnob) runKnob();
    if (!shelf.keep(piece, codeText(), left(), scene)) { say(U"the card can't be written, so nothing was loaded"); return; }
    auto next = std::make_unique<Loading>();
    next->piece = name;
    next->label = label;
    next->since = now();
    std::istringstream in(code);
    for (string l; std::getline(in, l);) next->lines.push_back(decode(l));
    if (next->lines.empty()) next->lines.push_back(U"");

    std::vector<Text> blocks;
    Arrival a;
    std::swap(lines, next->lines);            // these look at the open code
    Block b;
    for (int i = 0; i < int(lines.size()); i++) if (blockAt(i, b) && b.first == i) blocks.push_back(blockText(b));
    for (const Job& j : jobs()) if (j.text.placed) a.knobs.emplace(j.knob, j.text.range.place(j.text.at));
    const auto scenes = sceneList();
    std::swap(lines, next->lines);

    string& home = Compiler::home();
    const string homeWas = home;
    home.clear();
    for (const Text& t : blocks) try { if (t.compare(0, 6, U"scale ") == 0) home = Compiler::compile(plainLines(t)).scale; } catch (const Mistake&) {}
    if (started) {
        if (state.empty() && !scenes.empty()) itsScene = scenes[0].first;
        for (const Text& t : blocks) {
            if (itsScene.empty() || sceneOf(t.substr(0, t.find(U'\n'))) != itsScene) continue;
            try {
                const auto s = Compiler::compile(plainLines(t)).scene;
                a.scene = changesOf(*s);
                if (state.empty()) for (const Scene::Part& p : s->parts) state[p.name] = false;
                next->scene = itsScene;
                next->known["scene " + itsScene] = t;
            } catch (const Mistake& e) { next->messages[t] = {decode(e.text), true, e.line, e.column}; }
            break;
        }
        std::stable_sort(blocks.begin(), blocks.end(), [](const Text& x, const Text& y) { return partOf(x).empty() > partOf(y).empty(); });
        std::map<string, Text> codes;
        for (const Text& t : blocks) {
            const string part = partOf(t);
            const auto wanted = state.find(part);
            if (part.empty() || (!state.empty() && wanted == state.end())) continue;
            codes[part] = t;
            if (wanted != state.end() && wanted->second) next->away.insert(part);
        }
        std::map<string, bool> silent = silenced(codes, next->away);
        for (const Text& t : blocks) {
            const string part = partOf(t);
            const auto wanted = state.find(part);
            if (!part.empty() && !state.empty() && wanted == state.end()) continue;
            Message m{{}, true};
            try {
                Program p = Compiler::compile(plainLines(t));
                if (p.tempo > 0) a.tempo = p.tempo;
                if (p.global.present) a.global = p.global;
                if (p.key || p.scene) continue;
                next->known[nameOf(t)] = t;
                if (p.patch) {
                    a.synths.push_back(measured(*p.patch));
                    next->synths.insert(p.patch->name);
                    for (const Module& s : p.patch->modules)
                        if (s.kind->word == "sample" && !soundExists(s.dials[0].choice)) m = noSound(t, s.dials[0].choice);
                } else if (!p.part.empty()) {
                    const bool muted = silent[p.part];
                    keepSent(t, p.part, ++runs);
                    a.parts[p.part] = {p.pattern, runs, muted};
                    next->playing[p.part] = muted;
                    next->uses[p.part].assign(p.sounds.begin(), p.sounds.end());
                    for (const string& s : p.sounds) if (m.text.empty() && !next->synths.count(s) && !soundExists(s)) m = noSound(t, s);
                }
            } catch (const Mistake& e) { m = {decode(e.text), true, e.line, e.column}; }
            catch (const TooMuch& e) { m.text = decode(e.what()); }
            if (!m.text.empty()) next->messages[t] = m;
        }
        for (auto& p : a.parts) if (!effectsOf(next->known[p.first], next->uses[p.first], next->known).empty()) a.wet.insert(p.first);
        a.fromStart = name != piece;
        player.arrive(std::move(a));
        cueing.reset();
    }
    home = homeWas;
    hintUntil = 0;
    loading = std::move(next);
    if (!started || now() >= player.due()) land();
}

// The bar has come: the sound has changed already, now the code does.
inline void App::land() {
    const std::unique_ptr<Loading> l = std::move(loading);
    if (dirtyKnob) { dirtyKnob = false; }
    const string code = codeText();
    shelf.keep(piece, code, left(), scene);         // with what was typed since
    save();
    before = std::make_unique<Before>(Before{piece, code, left(), scene});

    while (!keysDown.empty()) letGo(keysDown.begin()->first);
    cameBack.clear();
    square = heldKnob = 0;
    dragKnob = dragSlot = -1;
    pulling = finger.ours = false;
    if (page == SOUND_PAGE) { page = CODE_PAGE; wantSound = false; screen.uncover(); }

    if (l->piece != piece) {
        piece = l->piece;
        file = shelf.path(piece);
        noteOpen = true;
        forgetAll();
        safe = {};
        line = col = scroll = 0;
        patch = Patch{};
        draft = origin = {};
    } else remember('x');
    lines = l->lines;
    menu.items.clear();
    grip = {};
    line = std::min(line, int(lines.size()) - 1);
    col = std::min(col, int(lines[size_t(line)].size()));
    leaveScene();
    follow = true;
    changed = now();

    playing = l->playing;
    away = l->away;
    scene = l->scene;
    known = l->known;
    synths.insert(l->synths.begin(), l->synths.end());
    for (auto& u : l->uses) uses[u.first] = u.second;
    messages = l->messages;
    waiting.clear();
    const double at = started ? player.due() : now();
    lights.erase(std::remove_if(lights.begin(), lights.end(), [&](const Light& x) { return x.start < at - 0.001; }), lights.end());
    hits.clear();
    takePlaces();
    if (started) player.turned();
    since = player.bar();
    if (page == FILES_PAGE) listPieces();
    choice = {piece, 0};
    naming = false;
    shelfScroll = 0;
    say(decode(l->label) + (page == FILES_PAGE ? U" is open. Undo goes back" : U" is open"));
}

inline void App::removeChoice() {
    if (!removable()) { say(loading ? U"not while something is on its way" : U"this one is open. Open another one first"); return; }
    const Choice c = choice;
    removed = shelf.remove(c.piece, c.take);
    if (removed.empty()) { say(U"that didn't work"); return; }
    if (before && before->piece == c.piece && !c.take && c.piece != piece) before.reset();
    listPieces();
    choice = {c.take ? c.piece : piece, 0};
    showChoice();
    say(decode(c.take ? "take " + std::to_string(c.take) : c.piece) + U" is gone. Undo brings it back");
}

// ---- a copy of everything

inline void App::useStick(bool out) {
    if (errand.valid() || stick.empty()) return;
    if (dirtyKnob) runKnob();
    save();
    const string device = stick, folder = shelf.folder;
    errand = std::async(std::launch::async, [=] { return out ? copyToStick(device, folder) : bringFromStick(device, folder); });
}

// ---- names

inline void App::finishNaming() {
    naming = false;
    const string from = choice.piece;
    while (!newName.empty() && newName.back() == ' ') newName.pop_back();
    if (newName == from || newName.empty()) return;
    if (loading) { say(U"not while something is on its way"); return; }
    if (from == piece) { changed = now(); save(); }          // it may not be on the card yet
    if (!shelf.rename(from, newName)) {
        say(Shelf::there(shelf.path(newName)) ? U"there is a piece called that already" : U"that name doesn't work");
        return;
    }
    if (before && before->piece == from) before->piece = newName;
    if (from == piece) {
        piece = newName;
        file = shelf.path(piece);
        shelf.opened(piece);
    }
    listPieces();
    choice = {newName, 0};
}

// ---- where everything is

inline std::vector<App::Spot> App::spots() const {
    std::vector<Spot> all;
    constexpr int LEFT_EDGE = 28, WIDE = 742, ROW = 72, TAKE_W = 220, TAKE_H = 76, GAP = 13;
    int y = 14;
    for (int i = 0; i < int(pieceList.size()); i++) {
        all.push_back({PIECE, i, 0, LEFT_EDGE, y, WIDE, ROW});
        y += ROW;
        const auto& takes = pieceList[size_t(i)].takes;
        if (pieceList[size_t(i)].name != choice.piece || takes.empty()) continue;
        const int count = int(takes.size()), hidden = allTakes || count <= TAKES ? 0 : count - TAKES + 1;
        for (int cell = 0; cell < count - hidden + (hidden > 0); cell++) {
            const Spot s{hidden && !cell ? OLDER : TAKE, i, hidden && !cell ? hidden : takes[size_t(cell + hidden - (hidden > 0))].number,
                         LEFT_EDGE + 28 + cell % 3 * (TAKE_W + GAP), y + cell / 3 * (TAKE_H + GAP), TAKE_W, TAKE_H};
            all.push_back(s);
        }
        y = all.back().y + TAKE_H + 26;
    }
    all.push_back({NEW, 0, 0, LEFT_EDGE, y, WIDE, ROW});
    y += ROW + 14;
    if (stick.empty() && !errand.valid()) all.push_back({NO_STICK, 0, 0, LEFT_EDGE, y, WIDE, 48});
    else for (int k = 0; k < 2; k++) all.push_back({k ? STICK_IN : STICK_OUT, 0, 0, LEFT_EDGE + k * (WIDE / 2 + 7), y, WIDE / 2 - 7, 64});
    return all;
}

// Scrolls to what was chosen with the keys.
inline void App::showChoice() {
    for (const Spot& s : spots()) {
        if (s.kind != PIECE && s.kind != TAKE) continue;
        if (pieceList[size_t(s.piece)].name != choice.piece || s.take != choice.take) continue;
        shelfScroll = std::clamp(shelfScroll, s.y + s.h + 20 - SHELF_ROWS * screen.ch, s.y - 14);
    }
}

// ---- keys and touch

// True when the key meant something here.
inline bool App::shelfKey(int code, char32_t sign) {
    if (naming) {
        if (code == KeyPress::ENTER) finishNaming();
        else if (code == KeyPress::ESCAPE) naming = false;
        else if (code == KeyPress::BACKSPACE) { if (!newName.empty()) newName.pop_back(); }
        else if (sign && sign < 127 && Shelf::letter(char(sign)) && newName.size() < Shelf::LONGEST && !(sign == U' ' && newName.empty())) newName += char(sign);
        return true;
    }
    if (code == KeyPress::ENTER) { press(0); return true; }
    if (code == KeyPress::DELETE) { removeChoice(); return true; }
    if (code != KeyPress::UP && code != KeyPress::DOWN && code != KeyPress::LEFT && code != KeyPress::RIGHT) return false;
    auto it = std::find_if(pieceList.begin(), pieceList.end(), [&](const Shelf::Piece& p) { return p.name == choice.piece; });
    if (it == pieceList.end()) return true;
    hintUntil = 0;
    if (code == KeyPress::UP || code == KeyPress::DOWN) {
        const long to = it - pieceList.begin() + (code == KeyPress::UP ? -1 : 1);
        if (to >= 0 && to < long(pieceList.size())) choice = {pieceList[size_t(to)].name, 0};
        allTakes = false;
    } else {                                  // the piece itself comes after its last take
        std::vector<int> all;
        for (const Shelf::Take& t : it->takes) all.push_back(t.number);
        all.push_back(0);
        const long at = std::find(all.begin(), all.end(), choice.take) - all.begin() + (code == KeyPress::LEFT ? -1 : 1);
        if (at >= 0 && at < long(all.size())) choice.take = all[size_t(at)];
        if (choice.take && long(all.size()) - 1 - at >= TAKES) allTakes = true;
    }
    showChoice();
    return true;
}

inline void App::shelfFinger() {
    if (finger.down && finger.fresh) {
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        fingerScroll = shelfScroll;
    } else if (finger.down && finger.ours) {
        if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14) finger.moved = true;
        if (finger.moved) shelfScroll = fingerScroll + finger.y0 - finger.y;       // drawShelf() keeps it in bounds
    } else if (!finger.down && finger.ours) {
        finger.ours = false;
        const int top = screen.oy + BOARD * screen.ch;
        if (!finger.moved && removable() && (finger.y0 - screen.oy) / screen.ch >= layoutRow() - 1 && finger.x0 < screen.ox + (LEFT + 3) * screen.cw + int(removeLabel().size()) * screen.cw) { removeChoice(); return; }
        if (!finger.moved && hasKeyboard() && (finger.y0 - screen.oy) / screen.ch >= layoutRow() - 1 && finger.x0 > screen.ox + (screen.cols - LEFT - 13) * screen.cw) nextLayout();
        if (!finger.moved && finger.y0 >= top && finger.y0 < top + SHELF_ROWS * screen.ch) shelfTap(finger.x0 - screen.ox, finger.y0 - top + shelfScroll);
    }
}

inline void App::shelfTap(int x, int y) {
    for (const Spot& s : spots()) {
        if (x < s.x || x >= s.x + s.w || y < s.y || y >= s.y + s.h) continue;
        const string name = pieceList[size_t(s.piece)].name;
        hintUntil = 0;
        if (s.kind == NEW) { naming = false; newPiece(); }
        else if (s.kind == NO_STICK) stick = findStick();
        else if (s.kind == STICK_OUT || s.kind == STICK_IN) useStick(s.kind == STICK_OUT);
        else if (s.kind == OLDER) allTakes = true;
        else if (s.kind == TAKE) { naming = false; choice = {name, s.take}; }
        else if (name == choice.piece && !choice.take) {     // once more: its name
            newName = naming ? shelf.freshName() : name;
            naming = true;
        } else {
            if (name != choice.piece) allTakes = false;
            naming = false;
            choice = {name, 0};
        }
        return;
    }
}

// ---- drawing

// "15:10", "YESTERDAY" or "24 DEC"
inline string App::when(time_t at) {
    static const char* const MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    const time_t today = time(nullptr);
    tm then{}, here{};
    localtime_r(&at, &then);
    localtime_r(&today, &here);
    char s[32];
    if (then.tm_year == here.tm_year && then.tm_yday == here.tm_yday) { snprintf(s, sizeof s, "%02d:%02d", then.tm_hour, then.tm_min); return s; }
    here.tm_mday--;
    here.tm_hour = 12;
    const time_t yesterday = mktime(&here);
    localtime_r(&yesterday, &here);
    if (then.tm_year == here.tm_year && then.tm_yday == here.tm_yday) return "YESTERDAY";
    return std::to_string(then.tm_mday) + " " + MONTHS[then.tm_mon];
}

inline std::vector<string> App::partsIn(const string& code) {
    std::vector<string> all;
    std::istringstream in(code);
    for (string l; std::getline(in, l);) {
        const string part = l.empty() || l[0] == ' ' ? "" : Compiler::partName(l);
        if (!part.empty()) all.push_back(part);
    }
    return all;
}

// Who was heard in a take, and who was silent.
inline Playing App::heardIn(const Shelf::Take& t) {
    std::map<string, Text> codes;
    std::set<string> out;
    string part;
    std::istringstream in(t.code);
    for (string l; std::getline(in, l);) {
        if (!l.empty() && l[0] != ' ') part = Compiler::partName(l);
        if (!part.empty() && t.playing.count(part)) codes[part] += decode(l) + U"\n";
    }
    for (auto& p : t.playing) if (p.second) out.insert(p.first);
    return silenced(codes, out);
}

inline void App::drawShelf() {
    if (!shelfView.width) shelfView.resize(screen.cols * screen.cw, SHELF_ROWS * screen.ch);
    Canvas& c = shelfView;
    c.fill(0, 0, c.width, c.height, BACK);
    const std::vector<Spot> all = spots();
    shelfScroll = std::clamp(shelfScroll, 0, std::max(0, all.back().y + all.back().h - c.height));
    auto small = [&](int right, int y, const string& s, Colour colour) { screen.small(c, right - 8 * int(s.size()), y, s, PALETTE[colour], false); };
    auto parts = [](size_t n) { return std::to_string(n) + (n == 1 ? " PART" : " PARTS"); };

    const Shelf::Take* chosen = nullptr;
    const Shelf::Piece* from = nullptr;
    int top = 0, bottom = 0;                  // of the chosen piece with its takes
    for (const Spot& s : all) {
        const int y = s.y - shelfScroll;
        const Shelf::Piece& p = pieceList[size_t(s.piece)];
        const bool here = s.kind < NEW && p.name == choice.piece;
        if (here) { if (!bottom) top = y; bottom = y + s.h; from = &p; }
        if (s.kind == TAKE && s.take == choice.take) for (const Shelf::Take& t : p.takes) if (t.number == s.take) chosen = &t;
        if (y > c.height || y + s.h < 0) continue;

        if (s.kind == NEW) screen.text(c, s.x + 28, y + 22, U"+ new", AMBER);
        else if (s.kind == NO_STICK) screen.small(c, s.x + 28, y + 16, "PLUG IN A USB STICK TO COPY EVERYTHING TO IT, OR TO BRING IT BACK", PALETTE[DIM], false);
        else if (s.kind == STICK_OUT || s.kind == STICK_IN) {
            const bool busy = errand.valid();
            c.frame(s.x, y, s.w, s.h, 1, PALETTE[busy ? DIM : AMBER]);
            screen.text(c, s.x + 28, y + 10, busy ? U"wait ..." : s.kind == STICK_OUT ? U"copy to the stick" : U"bring back", busy ? DIM : AMBER);
            screen.small(c, s.x + 28, y + 40, s.kind == STICK_OUT ? "ALL PIECES, TAKES AND YOUR LIBRARY" : "WHAT ISN'T HERE. NOTHING IS REPLACED", PALETTE[DIM], false);
        }
        else if (s.kind == PIECE) {
            const bool typing = here && naming;
            const Text name = decode(typing ? newName : p.name);
            screen.text(c, s.x + 28, y + 22, name, here ? BRIGHT : AMBER, here && !choice.take);
            if (typing) {
                if (std::fmod(now(), 1) < .5) c.fill(s.x + 28 + int(name.size()) * screen.cw, y + 22, screen.cw, screen.ch, PALETTE[BRIGHT]);
                c.fill(s.x + 28, y + 52, int(Shelf::LONGEST) * screen.cw, 2, PALETTE[DIM]);
                small(s.x + s.w - 18, y + 28, "TYPE A NAME, OR TAP FOR ANOTHER", AMBER);
                continue;
            }
            string tempo;
            for (size_t at = 0; at < p.code.size(); at = std::min(p.code.find('\n', at), p.code.size() - 1) + 1)
                if (p.code.compare(at, 6, "tempo ") == 0) { tempo = writeNumber(atof(p.code.c_str() + at + 6)) + " BPM   "; break; }
            small(s.x + s.w - 18, y + 28, tempo + parts(partsIn(p.code).size()) + "   " + (p.name == piece ? "NOW" : when(p.at)), here ? AMBER : DIM);
        } else {
            const bool lit = s.kind == TAKE && s.take == choice.take;
            if (lit) c.fill(s.x, y, s.w, s.h, 0x1C1200);
            c.frame(s.x, y, s.w, s.h, 1, lit ? PALETTE[BRIGHT] : FAINT);
            if (s.kind == OLDER) { screen.text(c, s.x + 14, y + 24, decode(std::to_string(s.take) + " older"), DIM); continue; }
            const auto t = std::find_if(p.takes.begin(), p.takes.end(), [&](const Shelf::Take& x) { return x.number == s.take; });
            const Playing heard = heardIn(*t);
            const size_t on = size_t(std::count_if(heard.begin(), heard.end(), [](auto& x) { return !x.second; }));
            screen.text(c, s.x + 14, y + 12, decode("take " + std::to_string(s.take)), lit ? BRIGHT : AMBER, lit);
            screen.small(c, s.x + 14, y + 48, when(t->at), PALETTE[lit ? AMBER : DIM], false);
            small(s.x + s.w - 14, y + 18, upper(t->scene.substr(0, 12)), lit ? AMBER : DIM);
            small(s.x + s.w - 14, y + 48, parts(t->playing.empty() ? partsIn(t->code).size() : on), lit ? AMBER : DIM);
        }
    }
    if (from) c.corners(28, top + 4, 742, bottom - top + (bottom - top > 72 ? 14 : -8), 16, 2, PALETTE[BRIGHT]);
    if (shelfScroll > 0) c.fill(0, 0, c.width, 1, FAINT);
    if (shelfScroll < all.back().y + all.back().h - c.height) c.fill(0, c.height - 1, c.width, 1, FAINT);
    screen.cover(c, BOARD);
    drawKinds();

    // Under the line: what is on its way, or what the choice plays.
    drawSoundLine(LEFT, screen.cols - LEFT);
    const int row = knobTop() + 2;
    if (hasKeyboard()) screen.text(screen.cols - LEFT - int(layoutName().size()), layoutRow(), layoutName(), AMBER);
    if (loading) {
        auto fill = [this](int x, int y, int w, int h, uint32_t k) { screen.box(x, y, w, h, k); };
        auto letters = [this](int x, int y, const string& s, uint32_t k, bool bold) { screen.small(x, y, s, k, bold); };
        const double due = player.due(), whole = due - loading->since;
        const int x = screen.ox + LEFT * screen.cw, y = screen.oy + row * screen.ch;
        const string says = upper(loading->label) + (due > 1e17 ? " WHEN IT GOES ON" : " AT THE NEXT BAR");
        plate(fill, letters, x, y, says, PALETTE[BRIGHT]);
        const int left = x + plateWidth(says) + 10, wide = screen.ox + (screen.cols - LEFT) * screen.cw - left;
        fill(left, y + 9, wide, 1, PALETTE[DIM]);
        if (due < 1e17) fill(left, y + 7, int(wide * std::clamp((now() - loading->since) / std::max(whole, .01), 0.0, 1.0)), 5, PALETTE[BRIGHT]);
        return;
    }
    if (removable() && from) {
        sign([this](int x, int y, int w, int h, uint32_t k) { screen.box(x, y, w, h, k); }, REMOVE, screen.ox + LEFT * screen.cw, screen.oy + layoutRow() * screen.ch + 8, PALETTE[AMBER]);
        screen.text(LEFT + 2, layoutRow(), decode(removeLabel()), AMBER);
    }
    if (now() < hintUntil) {                  // on two lines when it is long
        const size_t wide = size_t(screen.cols - 2 * LEFT);
        size_t cut = hint.size() <= wide ? hint.size() : hint.rfind(U' ', wide);
        if (cut == Text::npos) cut = wide;
        screen.text(LEFT, row, hint.substr(0, cut), BRIGHT);
        if (cut < hint.size()) screen.text(LEFT, row + 1, hint.substr(cut + (hint[cut] == U' '), wide), BRIGHT);
        return;
    }
    if (!from) return;
    std::vector<std::pair<string, bool>> names;             // and whether it is muted
    const Playing state = chosen ? heardIn(*chosen) : from->name == piece ? playing : Playing{};
    for (const string& part : partsIn(chosen ? chosen->code : from->code)) {
        auto it = state.find(part);
        if (state.empty()) names.push_back({part, false});
        else names.push_back({part, it == state.end() || it->second});
    }
    int column = LEFT, at = row;
    for (auto& n : names) {
        if (column + int(n.first.size()) > screen.cols - LEFT) { column = LEFT; at += 2; }
        if (at >= buttonTop() - 1 - (hasKeyboard() || removable())) break;
        screen.text(column, at, decode(n.first), n.second ? DIM : AMBER);
        column += int(n.first.size()) + 2;
    }
}
