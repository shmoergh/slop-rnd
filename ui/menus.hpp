// The two bars on every screen: the pages and the music on top, the buttons at
// the bottom. They don't stand on the text grid, so they are drawn as pictures.

#pragma once

#include "app.hpp"

// One colour over another, the more the closer to 1.
static uint32_t blend(uint32_t under, uint32_t over, double amount) {
    uint32_t c = 0;
    for (int shift : {16, 8, 0}) {
        const double a = under >> shift & 255, b = over >> shift & 255;
        c |= uint32_t(std::lround(a + (b - a) * std::clamp(amount, 0.0, 1.0))) << shift;
    }
    return c;
}

// The light that a box throws around itself.
static void shine(Canvas& c, int x, int y, int w, int h, double strength, int fromY) {
    constexpr double SOFT = 2 * M_SQRT2;
    auto along = [&](double at, double size) { return (std::erf(at / SOFT) - std::erf((at - size) / SOFT)) / 2; };
    for (int j = std::max(y - 7, fromY); j < std::min(y + h + 7, c.height); j++)
        for (int i = std::max(x - 7, 0); i < std::min(x + w + 7, c.width); i++) {
            uint32_t& pixel = c.pixels[size_t(j) * size_t(c.width) + size_t(i)];
            pixel = blend(pixel, PALETTE[BRIGHT], strength * along(i + .5 - x, w) * along(j + .5 - y, h));
        }
}

// How long ago the last beat was and how long one takes, in seconds.
inline std::pair<double, double> App::beat() const {
    const double length = 60 / player.tempo(), at = player.bar() * 4;
    return {(at - std::floor(at)) * length, length};
}

inline void App::drawHeader() {
    constexpr int BAR = 56, TEXT = 14;
    if (!header.width) header.resize(screen.wide(), screen.oy + 2 * screen.ch);
    auto x = [&](int column) { return screen.ox + column * screen.cw; };
    header.fill(0, 0, header.width, header.height, BACK);

    const Text tabs[] = {U"code", U"sound", U"scan"};
    const int here = page == CODE_PAGE ? 0 : scanning ? 2 : 1, from = x(TABS[here]), size = int(tabs[here].size()) * screen.cw;
    shine(header, from - 2, BAR, size + 4, 4, 0.5, BAR);
    header.fill(from, BAR, size, 3, PALETTE[BRIGHT]);
    header.fill(0, 0, header.width, BAR, PALETTE[DIM]);
    for (int i = 0; i < 3; i++) screen.text(header, x(TABS[i]), TEXT, tabs[i], BRIGHT, i == here);

    // From the right: each word, and whether it is bold
    std::vector<std::pair<Text, bool>> words;
    if (!started) words = {{U"starting", false}};
    else {
        char tempo[32], load[32];
        snprintf(tempo, sizeof tempo, "%g", std::round(player.tempo() * 10) / 10);
        snprintf(load, sizeof load, "%.0f%%", cpu);
        if (cpuTime > now() - 4) words = {{decode(load), true}, {U"cpu ", false}};
        else words = {{U"no audio", false}};
        words.insert(words.end(), {{U"  ", false}, {U" bpm", false}, {decode(tempo), true}});
    }
    int right = x(screen.cols - LEFT);
    for (auto& w : words) screen.text(header, right -= int(w.first.size()) * screen.cw, TEXT, w.first, BACK, w.second);

    // The light: on every beat, all the time in a pause, and off otherwise
    const Player::State state = playing.empty() ? Player::SILENT : player.state();
    const bool lit = state == Player::PAUSED || (state == Player::PLAYING && beat().first < BEAT);
    if (lit) shine(header, right - 30, 24, 8, 8, 1, 0);
    header.fill(right - 30, 24, 8, 8, lit ? 0xF5F5F5 : FAINT);

    if (intro) uncoverFromLeft(header, part(drawn - introSince, 0, 0.35));
    screen.strip(header, 0);
}

inline void App::drawButtons(const string& part) {
    auto it = playing.find(part);
    bool muted = it != playing.end() && it->second;
    const bool sound = page == SOUND_PAGE, scan = sound && scanning;
    const bool own = hasKeyboard();           // a terminal can't send all of them
    const Player::State state = player.state();
    const Text names[] = {sound ? U"try" : U"run", scan ? it == playing.end() ? U"start" : muted ? U"unmute" : U"mute" : sound ? U"remove" : muted ? U"unmute" : U"mute",
                          state == Player::PLAYING && !playing.empty() ? U"pause" : U"play", U"stop", U"undo"};
    const Text keys[] = {own ? U"[enter]" : U"[E]", sound && !scan ? U"[D]" : own && !sound ? U"[M]" : U"[T]", own ? U"[space]" : U"[P]", own ? U"[.]" : U"[K]", U"[Z]"};

    constexpr int BAR = 84, TEXT = 14, STEP = 11;
    const int above = screen.oy + buttonTop() * screen.ch;
    if (!footer.width) footer.resize(screen.wide(), screen.tall() - above);
    const int top = footer.height - BAR;
    footer.fill(0, 0, footer.width, footer.height, BACK);
    footer.fill(0, top, footer.width, BAR, PALETTE[DIM]);
    for (int i = 0; i < 5; i++) {
        const int x = screen.ox + (LEFT + i * STEP) * screen.cw;
        if (i == pressed && now() < pressedUntil) footer.fill(x - screen.cw, top, STEP * screen.cw, BAR, PALETTE[BRIGHT]);
        screen.text(footer, x, top + TEXT, names[i], BACK, true);
        screen.text(footer, x, top + TEXT + screen.ch, keys[i], BACK);
    }
    if (intro) uncoverFromLeft(footer, App::part(drawn - introSince, SWEEP - 0.3, 0.5));
    screen.strip(footer, above);
}

inline void App::uncoverFromLeft(Canvas& c, double amount) {
    const int from = int(amount * c.width);
    if (from < c.width) c.fill(from, 0, c.width - from, c.height, BACK);
}
