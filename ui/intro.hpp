// The build-up at the start, while the sound engine loads.

#pragma once

#include "app.hpp"

// ---- the ripple

// A drop falls into the middle of the dark screen. A few rings made of big
// pixels run outward and out of the picture. They start fast, get slower but
// never stop, and behind the last one the screen is there.
inline void App::startRipple(double from) {
    constexpr double RINGS = 84, APART = 24;         // how wide all of them are, and from one to the next
    const double wide = screen.wide() / 2.0 / Screen::DOT, tall = screen.tall() / 2.0 / Screen::DOT, far = std::hypot(wide, tall);
    screen.cast([=](int i, int j) -> uint32_t {
        static const uint32_t steps[] = {BACK, FAINT, PALETTE[DIM], PALETTE[AMBER], PALETTE[BRIGHT]};
        const double t = part(drawn, from, RIPPLE), front = (far + RINGS) * (.55 * t + .45 * landing(t));
        const double away = std::hypot(i + .5 - wide, j + .5 - tall), behind = front - away, d = dither(i, j);
        if (behind <= 0) return BACK;
        if (behind >= RINGS) return Screen::NEW;
        const double wave = .5 - .5 * std::cos(behind * 2 * M_PI / APART);
        const int step = std::clamp(int(wave * std::sqrt(wave) * soft((RINGS - behind) / RINGS * 1.3) * 4.8 / (1 + away / 160) + d), 0, 4);
        return step ? steps[step] : soft((behind - RINGS / 2) / (RINGS / 2)) > d ? Screen::NEW : BACK;
    });
}

// Another page comes in from its side, with a soft edge of the same pixels.
inline void App::startTurn(bool fromRight) {
    constexpr int EDGE = 46;
    const double from = drawn;
    const int wide = screen.wide() / Screen::DOT;
    turnUntil = from + TURN;
    screen.cast([=](int i, int j) {
        const double front = landing(part(drawn, from, TURN)) * (wide + EDGE), at = fromRight ? wide - 1 - i : i;
        return (front - at) / EDGE > dither(i, j) ? Screen::NEW : Screen::OLD;
    });
}

// ---- the build-up

// Something short, which has to be smooth.
inline bool App::moving() const {
    return screen.veiled() || intro || drawn < panelMoved + SLIDE || drawn < knobsSince + KNOBS_IN || drawn - beam.since < BEAM || (panel && drawn > foldAt);
}

inline bool App::animating() const {
    if (page == SOUND_PAGE && (live().age < 1 || (finger.down && finger.moved) || (scanning && (!lights.empty() || now() - heard.start < 3 || outlining.valid() || drawn - *std::max_element(padAt.begin(), padAt.end()) < AFTERGLOW)))) return true;
    return moving() || intro || panel || leaving == GOING || (loading && page == FILES_PAGE) || (cueing && page == CODE_PAGE) || drawn - beam.since < BEAM || now() < knobsSince + KNOBS_IN || (square && pulling && finger.moved);
}

// Hides the text that the line has not reached yet. The bars see to themselves.
inline void App::sweep() {
    double t = drawn - introSince;
    if (t > SWEEP + 0.4) intro = false;
    screen.scan = -1;
    if (!intro) return;
    int bottom = panel ? knobTop() - 1 : knobTop(), y = int(soft(part(t, 0, SWEEP)) * bottom * screen.ch);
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
    progress += (target - progress) * (1 - std::exp(-(drawn - progressAt) * 9));      // the same at any speed of drawing
    progressAt = drawn;

    const int row = knobTop() - 1, cw = screen.cw, ch = screen.ch;
    if (!canvas.width) canvas.resize(screen.cols * cw, 10 * ch);
    canvas.fill(0, 0, canvas.width, canvas.height, BACK);
    for (int y = ch; y < canvas.height; y += 2 * ch)
        for (int x = 2 * cw; x < canvas.width - cw; x += 5 * cw) canvas.fill(x, y, 3, 3, FAINT);
    if (t > 0.4) drawWaves(3 * cw, 24, 26 * cw, canvas.height - 48, kick);
    drawStates(32 * cw, 38, t - 0.4);

    // Corners that spread to their places.
    double open = landing(part(t, 0, 0.4));
    if (t > 0) {
        uint32_t colour = PALETTE[kick > 0.3 ? BRIGHT : AMBER];
        int in = int((1 - open) * 60), arm = int(34 * open), x0 = 2 * cw + in, y0 = 6 + in;
        int x1 = canvas.width - 2 * cw - in, y1 = canvas.height - 6 - in;
        for (int x : {x0, x1 - arm}) for (int y : {y0, y1 - 3}) canvas.fill(x, y, arm, 3, colour);
        for (int x : {x0, x1 - 3}) for (int y : {y0, y1 - arm}) canvas.fill(x, y, 3, arm, colour);
    }

    // At the end it closes like a shutter.
    int shut = int(soft(part(drawn, foldAt, FOLD)) * canvas.height / 2);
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
        double shown = landing(part(t, line * 0.08, 0.3));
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
