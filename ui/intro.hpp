// The build-up at the start, while the sound engine loads.

#pragma once

#include "app.hpp"

// ---- the ripple

// A drop falls into the middle of the dark screen. The rings are made of big
// pixels in our few colours, and what is between two of them is dithered.
inline void App::drawRipple() {
    constexpr int DOT = 5;
    static const int BAYER[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
                                    {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25}, {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
    const uint32_t steps[] = {BACK, FAINT, PALETTE[DIM], PALETTE[AMBER], PALETTE[BRIGHT]};
    if (!pond.width) pond.resize(screen.wide(), screen.tall());
    const double t = drawn - (rippleUntil - RIPPLE), wide = pond.width / 2.0 / DOT, tall = pond.height / 2.0 / DOT;
    const double front = std::hypot(wide, tall) * 1.05 * std::pow(part(t, 0, RIPPLE * .8), .85), calm = 1 - part(t, RIPPLE * .55, RIPPLE * .45);
    for (int j = 0; j * DOT < pond.height; j++)
        for (int i = 0; i * DOT < pond.width; i++) {
            const double behind = front - std::hypot(i + .5 - wide, j + .5 - tall);      // how long ago the first ring was here
            double light = 0;
            if (behind > 0) light = std::pow(.5 - .5 * std::cos(behind * 2 * M_PI / 24), 1.6) * std::exp(-behind / 60) * calm * 4.6;
            const int step = std::clamp(int(light + (BAYER[j % 8][i % 8] + .5) / 64), 0, 4);
            pond.fill(i * DOT, j * DOT, DOT, DOT, steps[step]);
        }
    screen.whole(pond);
}

// ---- the build-up

inline bool App::animating() const {
    if (page == SOUND_PAGE && (live().age < 1 || (finger.down && finger.moved) || (scanning && (!lights.empty() || now() - heard.start < 3 || outlining.valid() || drawn - *std::max_element(padAt.begin(), padAt.end()) < AFTERGLOW)))) return true;
    return drawn < rippleUntil || intro || panel || (loading && page == FILES_PAGE) || (cueing && page == CODE_PAGE) || drawn - beam.since < BEAM || now() < knobsSince + KNOBS_IN || (square && pulling && finger.moved);
}

// Hides the text that the line has not reached yet. The bars see to themselves.
inline void App::sweep() {
    double t = drawn - introSince;
    if (t > SWEEP + 0.4) intro = false;
    screen.scan = -1;
    if (!intro) return;
    int bottom = panel ? knobTop() - 1 : knobTop(), y = int(part(t, 0, SWEEP) * bottom * screen.ch);
    if (t < SWEEP) screen.scan = y;
    for (int row = 0; row < screen.rows; row++) {
        if (row >= bottom) break;
        int distance = y - row * screen.ch;
        for (int c = 0; c < screen.cols; c++) {
            Cell& cell = screen.at(c, row);
            if (distance < screen.ch) {
                cell = Cell{};
                if (row % 3 == 1 && c % 5 == 2) { cell.ch = U'·'; cell.colour = DIM; }
            } else if (distance < 4 * screen.ch && t < SWEEP && cell.ch != U' ') {
                unsigned noise = unsigned(c * 7 + row * 13 + int(t * 30) * 5);
                if (noise % 4 * screen.ch >= unsigned(distance - screen.ch)) cell.ch = U"#%&/<>=+*$01[]{}"[noise % 16];
                cell.colour = BRIGHT;
                cell.inverse = false;
            }
        }
    }
}

// Shoots up with every note and falls back.
inline double App::jump() const {
    double most = 0;
    for (const Light& l : lights) if (l.start <= drawn) most = std::max(most, std::exp((l.start - drawn) * 9));
    return most;
}

inline void App::drawPanel() {
    if (drawn > foldAt + FOLD) {
        panel = false;
        knobsSince = drawn;
        screen.uncover();
        return;
    }
    double t = drawn - panelSince - (intro ? 0.5 : 0), target = 1, kick = started ? jump() : 0;
    if (!loader.done) target = std::min(0.95, (drawn - loader.begun) / loader.expected);
    progress += (target - progress) * 0.25;

    const int row = knobTop() - 1, cw = screen.cw, ch = screen.ch;
    if (!canvas.width) canvas.resize(screen.cols * cw, 10 * ch);
    canvas.fill(0, 0, canvas.width, canvas.height, BACK);
    for (int y = ch; y < canvas.height; y += 2 * ch)
        for (int x = 2 * cw; x < canvas.width - cw; x += 5 * cw) canvas.fill(x, y, 3, 3, FAINT);
    if (t > 0.4) drawWaves(3 * cw, 24, 26 * cw, canvas.height - 48, kick);
    drawStates(32 * cw, 38, t - 0.4);

    // Corners that spread to their places.
    double open = 1 - std::pow(1 - part(t, 0, 0.4), 3);
    if (t > 0) {
        uint32_t colour = PALETTE[kick > 0.3 ? BRIGHT : AMBER];
        int in = int((1 - open) * 60), arm = int(34 * open), x0 = 2 * cw + in, y0 = 6 + in;
        int x1 = canvas.width - 2 * cw - in, y1 = canvas.height - 6 - in;
        for (int x : {x0, x1 - arm}) for (int y : {y0, y1 - 3}) canvas.fill(x, y, arm, 3, colour);
        for (int x : {x0, x1 - 3}) for (int y : {y0, y1 - arm}) canvas.fill(x, y, 3, arm, colour);
    }

    // At the end it closes like a shutter.
    int shut = int(part(drawn, foldAt, FOLD) * canvas.height / 2);
    if (shut) {
        canvas.fill(0, 0, canvas.width, shut, BACK);
        canvas.fill(0, canvas.height - shut, canvas.width, shut, BACK);
        canvas.fill(2 * cw, shut, canvas.width - 4 * cw, 2, PALETTE[BRIGHT]);
        canvas.fill(2 * cw, canvas.height - shut - 2, canvas.width - 4 * cw, 2, PALETTE[BRIGHT]);
    }
    screen.cover(canvas, row);
}

// Rows of waves from back to front, each hiding what is behind it. A
// crosshair follows the point being drawn.
inline void App::drawWaves(int left, int top, int width, int height, double kick) {
    const int ROWS = 12;
    const float time = float(drawn - panelSince), swing = float(height * (0.24 + 0.2 * kick));
    for (int i = 0; i < ROWS && i < progress * ROWS; i++) {
        float depth = float(i) / (ROWS - 1), f = float(i);
        int inset = int((1 - depth) * width * 0.14f), base = top + int(height * (0.3f + depth * 0.68f));
        int span = width - 2 * inset;
        double amount = std::min(progress * ROWS - i, 1.0);
        bool drawing = amount < 1 && !started;
        uint32_t colour = PALETTE[drawing || kick > 0.3 ? BRIGHT : depth < 0.35f ? DIM : AMBER];
        int before = base, y = base, end = int(span * amount);
        for (int x = 0; x < end; x++, before = y) {
            float u = float(x) / span, bell = (u - 0.5f) * 4.2f;
            float wave = std::fabs(std::sin(u * 17 + f * 1.3f + time * 1.6f) * 0.55f + std::sin(u * 31 - f * 0.9f - time * 2.3f) * 0.3f
                                   + std::sin(u * 7 + f * 0.5f + time) * 0.35f);
            y = base - int(std::exp(-bell * bell) * wave * swing);
            canvas.fill(left + inset + x, y, 1, base + 3 - y, BACK);
            canvas.fill(left + inset + x, std::min(before, y), 1, std::abs(y - before) + 2, colour);
        }
        if (drawing) {
            int x = left + inset + end;
            canvas.fill(x, top, 1, height, PALETTE[DIM]);
            canvas.fill(left, y, width, 1, PALETTE[DIM]);
            canvas.fill(x - 4, y - 4, 8, 8, PALETTE[BRIGHT]);
        }
    }
}

inline void App::drawStates(int left, int top, double t) {
    const int WIDE = 21, ch = screen.ch, cw = screen.cw;
    auto state = [&](int line, const Text& name, const Text& value, bool done) {
        double shown = part(t, line * 0.08, 0.3);
        screen.text(canvas, left, top + line * ch, name.substr(0, size_t(shown * name.size())), done ? BRIGHT : AMBER);
        if (shown == 1) screen.text(canvas, left + (WIDE - int(value.size())) * cw, top + line * ch, value, done ? BRIGHT : DIM);
    };
    double amount = loader.done ? 1 : std::min((drawn - loader.begun) / loader.expected, 0.99);
    Text value = loader.done ? U"ok" : drawn - loader.begun > 60 ? U"no answer" : decode(std::to_string(int(amount * 100)) + "%");
    state(0, U"supercollider", value, loader.done);
    if (t >= 0.3) {
        int y = top + ch + 6, width = WIDE * cw, filled = int(width * amount);
        canvas.fill(left, y, width, 14, FAINT);
        for (int j = 0; j < 14; j++)                        // slanted stripes
            for (int x = 0; x < filled; x++)
                if ((x + j) % 10 < 6) canvas.fill(left + x, y + j, 1, 1, PALETTE[loader.done ? BRIGHT : AMBER]);
    }
    int parts = 0;
    for (const Text& l : lines) parts += !partOf(l).empty();
    state(3, U"language", U"ok", true);
    state(4, U"parts", decode(std::to_string(parts)), parts > 0);
    state(5, U"audio", audioRate ? decode(std::to_string(audioRate / 1000) + " kHz") : U"wait", audioRate);
    state(6, U"queued", decode(std::to_string(waiting.size())), !waiting.empty());
}
