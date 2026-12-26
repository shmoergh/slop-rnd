// What surrounds the code: how loud each part is, stripes on the ones that are
// muted, and corners around the one the cursor is in.

#pragma once

#include "app.hpp"

inline void App::drawAround(const Block* current) {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    auto small = [this](int x, int y, const string& s, uint32_t c, bool bold) { screen.small(x, y, s, c, bold); };
    const int height = codeBottom() - TOP, top = screen.oy + TOP * screen.ch, bottom = screen.oy + codeBottom() * screen.ch;
    auto y = [&](int i) { return screen.oy + (TOP + i - scroll) * screen.ch; };
    auto ends = [&](int i) { return screen.ox + (CODE + layout[size_t(i)].to - layout[size_t(i)].from) * screen.cw; };       // of the text in a row
    const Player::State state = player.state();

    for (int i = 0; i < int(layout.size()) && i < scroll + height;) {
        Block b;
        const int at = layout[size_t(i)].line;
        if (at < 0 || !blockAt(at, b) || at != b.first) { i++; continue; }
        int last = i, next = i + 1;                       // its last row of code, and what comes after its messages
        for (; next < int(layout.size()) && layout[size_t(next)].line <= b.last; next++) if (layout[size_t(next)].line >= 0) last = next;
        const int first = i;
        i = next;
        if (next <= scroll) continue;

        const string part = partOf(lines[size_t(b.first)]);
        auto it = playing.find(part);
        if (it != playing.end() && state != Player::STOPPED) {
            if (it->second) {
                const int x = std::max(ends(first) + 2 * screen.cw, 547);
                if (first >= scroll && x < 690) stripes(fill, x, y(first) + 8, 736 - x, 12, PALETTE[DIM]);
            } else {
                const int orbit = player.orbit(part), steps = ((last - first + 1) * screen.ch - 8) / 8;
                const double loud = orbit >= 0 && orbit < 12 && state == Player::PLAYING ? 20 * std::log10(std::max(double(levels[size_t(orbit)]), 1e-5)) : -100;
                const int lit = int(std::lround(std::clamp((loud + 42) / 36, 0.0, 1.0) * steps));
                for (int k = 0; k < steps; k++) {
                    const int at = y(last + 1) - 4 - 8 * (k + 1) + 2;
                    if (at >= top && at + 5 <= bottom) screen.box(33, at, 10, 5, k >= lit ? FAINT : PALETTE[k >= steps - 2 ? BRIGHT : AMBER]);
                }
            }
        }
        if (!current || b.first != current->first) continue;

        // Four corners, those that can be seen
        const int left = 47, right = 739, up = y(first) - 3, down = y(next) + 3;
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
            const int x = 731 - plateWidth(label);
            if (layout[size_t(row)].line < 0 || ends(row) + 8 > x || (row == first && it != playing.end() && it->second)) continue;
            plate(fill, small, x, y(row) + 5, label, PALETTE[BRIGHT]);
            break;
        }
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

// The line above the panel is the sound itself, and flat in silence.
inline void App::drawSoundLine(int from, int to) {
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    for (int c = from; c < to; c++) screen.put(c, knobTop(), U' ', DIM);
    const int x = screen.ox + from * screen.cw, w = (to - from) * screen.cw, y = screen.oy + knobTop() * screen.ch + 14;
    if (page != CODE_PAGE || !trace(fill, x, y, w, 13, 2, PALETTE[AMBER])) fill(x, y - 1, w, 2, PALETTE[DIM]);
}
