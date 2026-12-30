// What surrounds the code: how loud each part is, stripes on the ones that are
// muted, corners around the one the cursor is in, and what is wrong.

#pragma once

#include "app.hpp"

inline void App::drawAround(const Block* current) {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
    const int height = codeBottom() - TOP, top = screen.oy + TOP * screen.ch, bottom = screen.oy + codeBottom() * screen.ch;
    auto y = [&](int i) { return screen.oy + (TOP + i - scroll) * screen.ch; };
    auto ends = [&](int i) { return screen.ox + (CODE + layout[size_t(i)].left + layout[size_t(i)].to - layout[size_t(i)].from) * screen.cw; };       // of the text in a row
    const Player::State state = player.state();

    for (int i = 0; i < int(layout.size()) && i < scroll + height;) {
        Block b;
        const int at = layout[size_t(i)].line;
        if (!blockAt(at, b) || at != b.first) { i++; continue; }
        const int first = i;
        int next = i + 1;                                 // what comes after it
        while (next < int(layout.size()) && layout[size_t(next)].line <= b.last) next++;
        const int last = next - 1;
        i = next;
        if (next <= scroll) continue;

        const string part = partOf(lines[size_t(b.first)]);
        auto it = playing.find(part);
        if (it != playing.end() && state != Player::STOPPED) {
            if (it->second) {
                const int x = std::max(ends(first) + 2 * screen.cw, 547);
                const int right = std::min(marksLeft() - 8, 736);
                if (first >= scroll && x < right - 40) stripes(fill, x, y(first) + 8, right - x, 12, PALETTE[DIM]);
            } else {
                // Six steps at the edge of the screen, the same for every part. Two lines without
                // a gap leave room for three.
                const bool tight = last == first && next < int(layout.size()) && !blank(lines[size_t(layout[size_t(next)].line)]);
                const int orbit = player.orbit(part), steps = tight ? 3 : 6;
                const double loud = orbit >= 0 && orbit < 12 && state == Player::PLAYING ? 20 * std::log10(std::max(double(levels[size_t(orbit)]), 1e-5)) : -100;
                const int lit = int(std::lround(std::clamp((loud + 42) / 36, 0.0, 1.0) * steps));
                for (int k = 0; k < steps; k++) {
                    const int at = y(first) - 3 + 8 * (steps - 1 - k);
                    if (at >= top - 4 && at + 5 <= bottom) screen.box(0, at, 10, 5, k >= lit ? FAINT : PALETTE[k >= steps - 2 ? BRIGHT : AMBER]);
                }
            }
        }

        // The scene that plays, and how close the next one is
        const string its = sceneOf(lines[size_t(b.first)]);
        if (!its.empty() && first >= scroll) {
            if (cueing && cueing->scene == its) {
                screen.box(547, y(first) + 13, 189, 1, PALETTE[DIM]);
                screen.box(547, y(first) + 11, int(189 * cueAmount()), 5, PALETTE[BRIGHT]);
            } else if (its == scene && it == playing.end() && !playing.empty() && state != Player::STOPPED)
                plate(fill, small, 720 - plateWidth("PLAYS"), y(first) + 5, "PLAYS", PALETTE[AMBER]);
        }

        // Light that runs down through it
        const int up = first >= scroll ? std::max(y(first) - 3, top) : y(first) - 3, down = y(next) + 3, left = 29 + layout[size_t(first)].left * screen.cw;
        int right = 779;                       // or left of the squares, when a corner would be under one
        for (int k = 1; k <= SQUARES; k++) for (int cy : {up + 7, down - 7}) if (std::abs(cy - squareY(k)) < SQUARE / 2 + 9) right = 744;
        if (drawn - beam.since < BEAM && blockText(b) == beam.block) {
            const int at = up + int(soft((drawn - beam.since) / BEAM) * (down - up + 50));
            auto light = [&](int from, int to, uint32_t c, bool over) {
                from = std::max({from, up, top - 4});
                to = std::min({to, down, bottom + 2});
                if (from >= to) return;
                if (over) screen.box(left, from, right - left, to - from, c);
                else screen.behind(left, from, right - left, to - from, c);
            };
            for (int k = 0; k < 5; k++) light(at - 10 * (k + 1), at - 10 * k, blend(BACK, PALETTE[AMBER], .20 - .04 * k), false);
            light(at, at + 3, PALETTE[BRIGHT], true);
        }
        if (!current || b.first != current->first) continue;

        // Four corners, those that can be seen
        for (int k = 0; k < 4; k++) {
            const bool low = k / 2, far = k % 2;
            const int cy = low ? down - 2 : up;
            if (cy < top - 4 || cy > bottom + 2) continue;
            screen.box(far ? right - 14 : left, cy, 14, 2, PALETTE[BRIGHT]);
            screen.box(far ? right - 2 : left, low ? down - 14 : up, 2, 14, PALETTE[BRIGHT]);
        }
        const Text text = blockText(b);
        auto was = known.find(nameOf(text));
        if (was == known.end() || was->second == text) continue;
        const string label = "CHANGED";
        for (int row = std::min(last, scroll + height - 1); row >= std::max(first, scroll); row--) {
            // At the right, and left of a square that is there
            bool beside = false;
            for (int k = 1; k <= SQUARES; k++) beside = beside || std::abs(y(row) + 14 - squareY(k)) < SQUARE / 2 + 10;
            const bool marked = markStep() && row == first && !part.empty();
            const int x = (marked ? marksLeft() - 6 : beside ? std::min(right - 8, 744) : right - 8) - plateWidth(label);
            if (ends(row) + 8 > x || (row == first && it != playing.end() && it->second)) continue;
            plate(fill, small, x, y(row) + 5, label, PALETTE[BRIGHT]);
            break;
        }
    }
}

// What is wrong, right where it is: a wavy line under the word, and a plate
// with the reason that floats over the code. It stays out of the cursor's way.
inline void App::drawTips(int cursorRow) {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    const int top = screen.oy + TOP * screen.ch, bottom = screen.oy + codeBottom() * screen.ch;
    tips.clear();
    if (messages.empty()) return;
    Block b;
    for (int i = 0; i < int(lines.size()); i++) {
        if (!blockAt(i, b) || b.first != i) continue;
        const Text text = blockText(b);
        auto it = messages.find(text);
        if (it == messages.end()) continue;
        const Message& m = it->second;
        const int at = std::clamp(b.first + m.line, b.first, b.last);
        const Text& l = lines[size_t(at)];

        // The word at that place, or the one before it
        auto ends = [](char32_t c) { return c < 128 && strchr(" []<>{}(),:~|*!@/?", int(c)); };
        size_t from = std::min(size_t(std::max(m.column, 0)), l.size());
        while (from > 0 && (from == l.size() || l[from] == U' ')) from--;
        while (m.column >= int(l.size()) && from > 0 && !ends(l[from]) && !ends(l[from - 1])) from--;
        size_t to = from;
        while (to < l.size() && !ends(l[to])) to++;
        to = std::max(to, from + 1);
        int row, left;
        if (!rowOf(at, from, row, left) || row < TOP || row >= codeBottom()) continue;
        const int x = screen.ox + left * screen.cw, y = screen.oy + row * screen.ch, wide = int(to - from) * screen.cw;

        // Its text, in lines of up to 76 letters
        std::vector<string> says;
        const string all = upper(plain(m.text));
        for (size_t a = 0; a < all.size();) {
            size_t size = std::min<size_t>(76, all.size() - a);
            const size_t space = all.rfind(' ', a + size);
            if (a + size < all.size() && space != string::npos && space > a) size = space - a;
            says.push_back(all.substr(a, size));
            a = all.find_first_not_of(' ', a + size);
        }
        size_t longest = 0;
        for (const string& s : says) longest = std::max(longest, s.size());
        const int w = int(longest) * 8 + 10, h = 18 * int(says.size());
        const uint32_t colour = PALETTE[m.error ? BRIGHT : AMBER];
        int px = 744 - w, py = y + 5;
        if (m.error) {
            for (int k = 0; k < wide; k++) fill(x + k, y + 25 - (k / 5 % 2 ? 4 - k % 5 : k % 5) * 3 / 4, 1, 2, colour);
            const int middle = x + std::min(wide / 2, 34), under = cursorRow - scroll + TOP;
            const bool above = y + 35 + h > bottom || (under > row && screen.oy + under * screen.ch < y + 35 + h);
            px = std::clamp(middle + 24, 30, 744 - w);
            py = above && y - h - 7 >= top - 4 ? y - h - 7 : y + 35;
            const int end = py > y ? py + 9 : py + h - 9;          // the way there
            if (py > y) fill(middle, y + 27, 2, end - y - 27, colour);
            else fill(middle, end, 2, y + 3 - end, colour);
            if (px > middle) fill(middle, end, px - middle, 2, colour);
        }
        fill(px - 3, py - 3, w + 6, h + 6, BACK);
        for (int j = 0; j < 6; j++) fill(px, py + j, w - 6 + j, 1, colour);
        fill(px, py + 6, w, h - 6, colour);
        if (m.error && px <= x + 40) fill(x + std::min(wide / 2, 34), py > y ? py - 3 : py + h, 2, 3, colour);
        for (size_t k = 0; k < says.size(); k++) screen.small(px + 4, py + 1 + 18 * int(k), says[k], BACK, true);
        tips.push_back({text, px, py, w, h});
    }
}

// A dial: striped as far as it is turned, with its scale, its ends, and what it
// belongs to. One with a middle is striped from there. "moved" is where
// something else has it right now, or below 0.
inline void App::drawDial(int c, int row, double amount, bool middle, Colour colour, const string& low, const string& what, const string& high, double moved) {
    auto fill = [this](int x, int y, int w, int h, uint32_t k) { screen.box(x, y, w, h, k); };
    const int x = screen.ox + c * screen.cw, y = screen.oy + (row + 1) * screen.ch + 1, w = BAR * screen.cw;
    const int at = std::clamp(int(std::lround(amount * w)), 0, w), half = w / 2, from = middle ? std::min(at, half) : 0, to = middle ? std::max(at, half) : at;
    fill(x, y, w, 13, FAINT);
    if (to > from) {
        // The stripes stay where they are, however far they go
        auto part = [&](int px, int py, int pw, int ph, uint32_t k) {
            const int a = std::max(px, x + from), b = std::min(px + pw, x + to);
            if (a < b) screen.box(a, py, b - a, ph, k);
        };
        stripes(part, x, y, w, 13, PALETTE[colour == ORANGE ? ORANGE : AMBER]);
    }
    if (moved >= 0) fill(x + std::clamp(int(moved * w), 2, w - 2) - 2, y - 1, 4, 15, PALETTE[ORANGE]);
    fill(x + std::clamp(at, 2, w - 2) - 2, y - 3, 4, 19, PALETTE[BRIGHT]);
    ruler(fill, x, y + 16, w, PALETTE[DIM]);
    if (!low.empty()) screen.small(x, y + 25, low, PALETTE[DIM], false);
    if (!high.empty()) screen.small(x + w - 8 * int(high.size()), y + 25, high, PALETTE[DIM], false);
    if (!what.empty()) screen.small(x + w / 2 - 4 * int(what.size()), y + 25, what, PALETTE[DIM], false);
}

// One without a job.
inline void App::drawNoDial(int c, int row) {
    const int x = screen.ox + c * screen.cw, y = screen.oy + (row + 1) * screen.ch + 7, w = BAR * screen.cw;
    screen.box(x, y, w, 1, FAINT);
    for (int end : {x, x + w - 1}) screen.box(end, y - 4, 1, 9, PALETTE[DIM]);
}

// The line above the panel is the sound itself, and flat in silence. In a
// pause it is striped, and says for how long.
inline void App::drawSoundLine(int from, int to) {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    for (int c = from; c < to; c++) screen.put(c, knobTop(), U' ', DIM);
    const int x = screen.ox + from * screen.cw, w = (to - from) * screen.cw, y = screen.oy + knobTop() * screen.ch + 14;
    if (heldSince) {
        auto small = [this](int px, int py, const string& s, uint32_t c, bool bold) { screen.small(px, py, s, c, bold); };
        char time[32];
        const int seconds = int(now() - heldSince);
        snprintf(time, sizeof time, "HOLD %d:%02d", seconds / 60, seconds % 60);
        const int px = x + w - plateWidth(time), py = y - 14;
        stripes(fill, x, py + 8, px - 9 - x, 12, PALETTE[AMBER], 12, 5);
        plate(fill, small, px, py + 5, time, PALETTE[BRIGHT]);
        return;
    }
    if (page == SOUND_PAGE || !trace(fill, x, y, w, 13, 2, PALETTE[AMBER])) fill(x, y - 1, w, 2, PALETTE[DIM]);
}
