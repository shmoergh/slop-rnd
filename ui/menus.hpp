// The two bars on every screen: the pages and the music on top, the buttons at
// the bottom. They don't stand on the text grid, so they are drawn as pictures.

#pragma once

#include "app.hpp"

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

    if (page == CODE_PAGE) hatch([this](int i, int j) { header.fill(i, j, 1, 1, HATCH); }, 0, BAR, header.width, header.height - BAR);

    const Text tabs[] = {U"code", U"library"};
    const int here = page == FILES_PAGE || page == LIBRARY_PAGE || (page == SOUND_PAGE && scanning), from = x(TABS[here]), size = int(tabs[here].size()) * screen.cw;
    shine(header, from - 2, BAR, size + 4, 4, 0.5, BAR);
    header.fill(from, BAR, size, 3, PALETTE[BRIGHT]);
    header.fill(0, 0, header.width, BAR, PALETTE[DIM]);
    for (int i = 0; i < 2; i++) screen.text(header, x(TABS[i]), TEXT, tabs[i], BRIGHT, i == here);

    // From the right: each word, and whether it is bold
    std::vector<std::pair<Text, bool>> words;
    if (!started) words = {{U"starting", false}};
    else {
        char tempo[32], percent[32];
        snprintf(tempo, sizeof tempo, "%g", std::round(player.tempo() * 10) / 10);
        snprintf(percent, sizeof percent, "%.0f%%", cpu);
        if (cpuTime > now() - 4) {
            // The last minute of it, as bars. Twice as high is four times as much.
            const Text number = decode(percent);
            const int bars = x(screen.cols - LEFT - 3) - std::max(int(number.size()), 3) * screen.cw - 69;
            for (int i = 0; i < MINUTE; i++) {
                const int high = std::min(16, int(std::ceil(std::sqrt(loads[size_t(i)] / 100) * 16)));
                header.fill(bars + 4 * i, 38 - high, 3, high, BACK);
            }
            header.fill(bars, 39, 4 * MINUTE - 1, 1, BACK);
            words = {{number, true}, {Text(size_t(std::max(3 - int(number.size()), 0)) + 5, U' '), false}};
        }
        else words = {{U"no audio", false}};
        words.insert(words.end(), {{U"  ", false}, {U" bpm", false}, {decode(tempo), true}});
    }
    powerSign([this](int i, int j, int w, int h, uint32_t c) { header.fill(i, j, w, h, c); }, POWER_X + 18, 29, 10, 3, leaving ? PALETTE[BRIGHT] : BACK);
    int right = x(screen.cols - LEFT - 3);
    for (auto& w : words) screen.text(header, right -= int(w.first.size()) * screen.cw, TEXT, w.first, BACK, w.second);

    // The light: on every beat, all the time in a pause, and off otherwise
    const Player::State state = playing.empty() ? Player::SILENT : player.state();
    const bool lit = state == Player::PAUSED || (state == Player::PLAYING && beat().first < BEAT);
    if (lit) shine(header, right - 30, 24, 8, 8, 1, 0);
    header.fill(right - 30, 24, 8, 8, lit ? 0xF5F5F5 : FAINT);

    if (intro) uncoverFromLeft(header, landing(part(drawn - introSince, 0, 0.45)));
    screen.strip(header, 0);
}

inline void App::drawButtons(const string& part) {
    auto it = playing.find(part);
    const bool muted = it != playing.end() && quieted(part);
    const bool sound = page == SOUND_PAGE, scan = sound && scanning, files = page == FILES_PAGE, library = page == LIBRARY_PAGE;
    const Player::State state = player.state();
    const Text names[] = {library ? renaming ? U"done" : U"take" : files ? naming ? U"done" : U"load" : sound ? U"try" : U"run", library ? ownIdea() ? U"remove" : U"keep" : files ? U"keep" : scan ? it == playing.end() ? U"start" : muted ? U"unmute" : U"mute" : sound ? U"remove" : muted ? U"unmute" : U"mute",
                          state == Player::PLAYING && !playing.empty() ? U"pause" : U"play", U"stop", library && trial ? U"back" : U"undo"};
    const string keys[] = {files || library ? "ENTER" : "ALT+ENTER", library ? "ALT+K" : files ? "ALT+S" : sound && !scan ? "ALT+D" : "ALT+M", "ALT+SPACE", "ALT+.", library && trial ? "ESC" : "ALT+Z"};

    constexpr int BAR = 84, TEXT = 14, STEP = 11;
    const int above = screen.oy + buttonTop() * screen.ch;
    if (!footer.width) footer.resize(screen.wide(), screen.tall() - above);
    const int top = footer.height - BAR;
    footer.fill(0, 0, footer.width, footer.height, BACK);
    footer.fill(0, top, footer.width, BAR, PALETTE[DIM]);
    const bool plays = state == Player::PLAYING && !playing.empty();
    const Sign signs[] = {sound ? PLAY : RUN, library ? ownIdea() ? REMOVE : KEEP : files ? KEEP : scan && it == playing.end() ? PLAY : sound && !scan ? REMOVE : MUTE, plays ? PAUSE : PLAY, STOP, UNDO};
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { footer.fill(x, y, w, h, c); };
    auto lit = [&](int i) { return (i == 2 && plays) || (i == pressed && now() < pressedUntil); };
    for (int i = 0; i < 5; i++) {
        const int x = screen.ox + (LEFT + i * STEP) * screen.cw, w = STEP * screen.cw;
        uint32_t light = PALETTE[DIM];
        if (lit(i)) {                         // lit while it plays, with a corner cut off
            light = PALETTE[i == 2 && plays && i == pressed && now() < pressedUntil ? AMBER : BRIGHT];
            footer.fill(x - screen.cw, top, w, BAR - 14, light);
            for (int j = 0; j < 14; j++) footer.fill(x - screen.cw + j, top + BAR - 14 + j, w - j, 1, light);
        } else if (i && !lit(i - 1)) footer.fill(x - screen.cw - 1, top + 16, 2, 52, BACK);
        screen.text(footer, x, top + TEXT, names[i], BACK, true);
        footer.fill(x - 5, top + 46, int(keys[i].size()) * 8 + 10, 21, BACK);        // its keys
        screen.small(footer, x, top + 49, keys[i], light, true);
        sign(fill, signs[i], x + 112, top + TEXT + 7, BACK);
    }
    if (intro) uncoverFromLeft(footer, landing(App::part(drawn - introSince, SWEEP - 0.3, 0.6)));
    screen.strip(footer, above);
}

inline void App::uncoverFromLeft(Canvas& c, double amount) {
    const int from = int(amount * c.width);
    if (from < c.width) c.fill(from, 0, c.width - from, c.height, BACK);
}
