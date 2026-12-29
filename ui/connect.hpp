// Connecting knobs by touch: the four squares at the right edge of the code,
// each next to a real knob. Pull a line from a free one to a setting in the
// code, and the knob turns it. Tap a square twice to take its knob off.

#pragma once

#include "app.hpp"

// ---- by touch

// The square at a place on the screen, from 1, or 0. A finger needs more room than an eye.
inline int App::squareAt(int x, int y) const {
    for (int k = 1; k <= SQUARES; k++) if (x >= 736 && std::abs(y - squareY(k)) <= SQUARE / 2 + 20) return k;
    return 0;
}

inline bool App::connected(int knob) const {
    const std::vector<Job> all = jobs();
    return std::any_of(all.begin(), all.end(), [&](const Job& j) { return j.knob == knob; });
}

// True when the finger is about a square.
inline bool App::squareFinger() {
    if (finger.down && finger.fresh) {
        square = panel ? 0 : squareAt(finger.x, finger.y);
        if (!square) return false;
        finger.fresh = finger.moved = false;
        finger.ours = true;
        finger.x0 = finger.x;
        finger.y0 = finger.y;
        pulling = !connected(square);
        if (!pulling && square == tapped && now() - tappedAt < 0.45) {
            unplug(square);
            tapped = square = 0;
            finger.ours = false;
            return true;
        }
        tapped = pulling ? 0 : square;
        if (!pulling && hasTestKnob()) chosenKnob = square;
        tappedAt = now();
        return true;
    }
    if (!square) return false;
    if (finger.down) {
        if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14) { finger.moved = true; tapped = 0; }
        return true;
    }
    const int knob = square;
    const Text name = decode("knob " + std::to_string(knob));
    square = 0;
    finger.ours = false;
    if (pulling && finger.moved) {
        Plug p;
        if (plugAt(finger.x, finger.y, p)) plug(knob, p);
        else if (!p.why.empty()) say(p.why);
    } else if (pulling) say(U"pull a line from " + decode(std::to_string(knob)) + U" to a word in the code");
    else if (finger.moved) say(name + U" is in use. Tap it twice to free it");
    else for (const Job& j : jobs()) if (j.knob == knob) { say(name + U" turns " + decode(j.word) + U" of " + decode(j.part) + U". Tap twice to free it"); break; }
    return true;
}

// What a finger with a line would connect: the closest setting to it. Without
// one, "why" says what is wrong with the line under the finger.
inline bool App::plugAt(int x, int y, Plug& p) const {
    if (x >= 736 || y < screen.oy + (TOP - 1) * screen.ch || y >= screen.oy + codeBottom() * screen.ch) return false;
    double best = 1.6;
    for (int r = 0; r < codeBottom() - TOP && r + scroll < int(layout.size()); r++) {
        const int at = layout[size_t(r + scroll)].line;
        const double away = std::fabs((y - screen.oy) / double(screen.ch) - (TOP + r + .5));
        Block b;
        if (away >= best || !blockAt(at, b)) continue;
        int taken = 0;
        Socket s;
        if (findSocket(plainLines(blockText(b)), size_t(at - b.first), s, &taken)) { best = away; p = {b, s, {}}; }
        else if (away <= .5 && taken) {
            p.why = U"this is on knob " + decode(std::to_string(taken)) + U" already";
            return false;                      // and not on the line next to it
        }
        else if (away <= .5 && !blank(lines[size_t(at)])) p.why = U"a knob can't turn this";
    }
    return best < 1.6;
}

// Runs a block that was changed by a touch, unless there are other changes in it
// that were not run yet. It never starts the music.
inline void App::follows(const Text& before, const Text& after) {
    messages.erase(before);
    std::replace(waiting.begin(), waiting.end(), before, after);
    auto it = known.find(nameOf(before));
    const string part = partOf(before);
    if (it != known.end() && it->second == before) evaluate(after, true);
    else if (playing.count(part) || synths.count(synthOf(before.substr(0, before.find(U'\n'))))) say(U"run the part to use it");
}

inline void App::plug(int knob, const Plug& p) {
    const Text before = blockText(p.block);
    const std::vector<string> was = plainLines(before), is = plugged(was, p.socket, knob);
    auto wrong = [](const std::vector<string>& code) {
        try { Compiler::compile(code); } catch (const Mistake& m) { return m.text; } catch (const TooMuch& m) { return string(m.what()); }
        return string();
    };
    const string mistake = wrong(is);
    if (!mistake.empty() && wrong(was).empty()) { say(decode(mistake)); return; }
    lastEdit = 0;
    remember('k');
    lastEdit = 0;
    anchor.line = -1;
    const int at = p.block.first + p.socket.line;
    if (p.socket.below) {
        lines.insert(lines.begin() + at + 1, decode(is[size_t(p.socket.line) + 1]));
        if (line > at) line++;
    } else {
        const Text fresh = decode(is[size_t(p.socket.line)]);
        if (line == at && col >= int(p.socket.end)) col += int(fresh.size()) - int(lines[size_t(at)].size());
        else if (line == at) col = std::min(col, int(p.socket.at));
        lines[size_t(at)] = fresh;
    }
    knobs.put(knob, p.socket.range.place(p.socket.value));
    player.turned(knob);
    turnedAt[size_t(knob)] = now();
    view = KNOBS_VIEW;                         // to turn it there as well
    Block b;
    if (blockAt(at, b)) follows(before, blockText(b));
}

inline void App::unplug(int knob) {
    lastEdit = 0;
    remember('k');
    lastEdit = 0;
    anchor.line = -1;
    std::map<int, Text> were;                  // the blocks it is in, by their first line
    Block b;
    for (const Job& j : jobs()) {
        if (j.knob != knob || !blockAt(j.line, b)) continue;
        were.emplace(b.first, blockText(b));
        Text& l = lines[size_t(j.line)];
        const string old = plain(l);
        const string rest = unplugged(old, j.text, j.text.range.value(knobs.at(knob)));
        // Only the knob goes, whatever letters are in a comment behind it.
        const size_t to = j.text.word + (old.size() - rest.size()) + writeNumber(j.text.range.value(knobs.at(knob))).size();
        if (line == j.line && col >= int(to)) col -= int(old.size() - rest.size());
        else if (line == j.line) col = std::min(col, int(j.text.word));
        l.replace(j.text.word, to - j.text.word, decode(writeNumber(j.text.range.value(knobs.at(knob)))));
    }
    for (auto& w : were) if (blockAt(w.first, b)) follows(w.second, blockText(b));
}

// ---- drawing

// Where a word is on the screen: its row, also above or below what can be seen.
inline bool App::rowOf(int at, size_t column, int& row, int& left) const {
    for (size_t i = 0; i < layout.size(); i++) {
        const Visual& v = layout[i];
        if (v.line != at || int(column) < v.from || int(column) >= v.to) continue;
        row = TOP + int(i) - scroll;
        left = CODE + v.left + int(column) - v.from;
        return true;
    }
    return false;
}

inline void App::drawSquares() {
    const int top = screen.oy + TOP * screen.ch, bottom = panel ? screen.oy + codeBottom() * screen.ch : closingLine();
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
    auto around = [&](int row, int column, size_t size, int arm, int thick, Colour c) {
        corners(fill, screen.ox + column * screen.cw - 3, screen.oy + row * screen.ch + 2, int(size) * screen.cw + 6, 25, arm, thick, PALETTE[c]);
    };
    // A line from a square to the end of a word, and light behind the word if it is connected
    auto wire = [&](int knob, int at, size_t from, size_t to, uint32_t colour, int thick, Colour light, bool connected = true) {
        int row, left;
        if (!rowOf(at, from, row, left)) return;
        const int right = left + int(to - from);
        const bool seen = row >= TOP && row < codeBottom() + !panel;
        if (seen && connected) for (int c = left; c < right; c++) {
            Cell& cell = screen.at(c, row);
            cell.colour = light;
            cell.inverse = true;
            cell.glow = NONE;
        }
        const double y = screen.oy + (row + .5) * screen.ch;   // it still points there from beyond the edge
        screen.wire(SQUARE_X, squareY(knob), screen.ox + right * screen.cw + 7, y, thick, colour, top, bottom);
    };
    const std::vector<Job> all = jobs();
    std::set<int> used;
    for (const Job& j : all) {
        used.insert(j.knob);
        if (j.knob > SQUARES) continue;
        const Text& l = lines[size_t(j.line)];
        const size_t from = l.find_first_not_of(U' ');
        const bool turning = now() - turnedAt[size_t(j.knob)] < 0.4;
        wire(j.knob, j.line, from, std::min(l.find_first_of(U" :", from), l.size()), turning ? PALETTE[AMBER] : FAINT, 1, turning ? BRIGHT : AMBER);
    }
    if (square && pulling && finger.moved) {
        // Everything it could go to, and what it would go to now
        for (int r = TOP; r < codeBottom() && r - TOP + scroll < int(layout.size()); r++) {
            const Visual& v = layout[size_t(r - TOP + scroll)];
            Block b;
            Socket s;
            if (v.from || !blockAt(v.line, b) || !findSocket(plainLines(blockText(b)), size_t(v.line - b.first), s)) continue;
            around(r, CODE + v.left + int(s.from), s.to - s.from, 5, 1, DIM);
        }
        Plug p;
        if (plugAt(finger.x, finger.y, p)) {
            const int at = p.block.first + p.socket.line;
            const Text& l = lines[size_t(at)];
            wire(square, at, p.socket.from, p.socket.to, PALETTE[BRIGHT], 2, BRIGHT, false);
            int row, left;
            if (rowOf(at, p.socket.from, row, left) && row >= TOP && row < codeBottom()) {
                around(row, left, p.socket.to - p.socket.from, 8, 2, BRIGHT);
                // What it is and how far the knob would turn it, behind the line
                const string says = upper(plain(l.substr(p.socket.from, p.socket.to - p.socket.from))) + "  " + shortNumber(p.socket.range.low) + " TO " + shortNumber(p.socket.range.high);
                const int x = screen.ox + (left + int(l.size() - p.socket.from) + 1) * screen.cw;
                plate(fill, small, std::min(x, 736 - plateWidth(says)), screen.oy + row * screen.ch - (row > TOP ? 9 : -5), says, PALETTE[BRIGHT]);
            }
        } else screen.wire(SQUARE_X, squareY(square), finger.x, std::clamp(finger.y, top, bottom), 2, PALETTE[AMBER], top, bottom);
    }
    for (int k = 1; k <= SQUARES; k++) {
        const bool on = used.count(k) || (k == square && pulling), bright = k == square || now() - turnedAt[size_t(k)] < 0.4;
        const int y = squareY(k) - SQUARE / 2;
        screen.box(SQUARE_X, y, SQUARE, SQUARE, on ? PALETTE[bright ? BRIGHT : AMBER] : FAINT);
        screen.letter(SQUARE_X + (SQUARE - screen.cw) / 2, y + (SQUARE - screen.ch) / 2, char32_t('0' + k), on ? BACK : PALETTE[DIM], true);
        if (on && k == chosenKnob) screen.box(SQUARE_X + 14, y + 40, SQUARE - 28, 3, BACK);
    }
}

// With a line at the top or the bottom of the code, the code moves along.
inline void App::pullAlong() {
    if (!square || !pulling || !finger.moved || drawn - scrolledAt < 0.09) return;
    const int by = finger.y < screen.oy + (TOP + 1) * screen.ch ? -1 : finger.y >= screen.oy + (codeBottom() - 1) * screen.ch ? 1 : 0;
    scroll += by;
    scrolledAt = drawn;
}
