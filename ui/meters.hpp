// What the sound engine says about the sound: how loud every part is, and the
// wave to draw. It is measured there by bench/meters.scd.

#pragma once

#include "app.hpp"

// Worth asking often: something sounds, or just did, and it can be seen.
inline bool App::listening() const {
    if (!started || panel || scanning || picking) return false;
    return (!playing.empty() && player.state() == Player::PLAYING) || now() - loudAt < 1.5;
}

inline double App::nextQuestion() const {
    if (!started || panel || scanning) return 1e18;
    return askedAt + (listening() ? 0.04 : 0.25);
}

// Which sound the wave is of: everything on the code page, and only this synth
// on its own page.
inline void App::choose() {
    std::array<float, 13> much{};
    if (page != SOUND_PAGE) much[12] = 1;
    else {
        much[size_t(Player::ORBITS) - 1] = 1;                     // where single notes are tried
        for (auto& p : playing) {
            const int orbit = player.orbit(p.first);
            auto it = uses.find(p.first);
            const bool here = draft.part.empty() ? it != uses.end() && std::count(it->second.begin(), it->second.end(), patch.name) : p.first == draft.part;
            if (here && orbit >= 0 && orbit < 12) much[size_t(orbit)] = 1;
        }
    }
    if (much == chosen && now() - chosenAt < 1) return;           // told again now and then, as the engine may be new
    chosen = much;
    chosenAt = now();
    std::string m("/c_setn\0,iifffffffffffff\0\0\0", 28);
    oscWord(m, 15620);
    oscWord(m, 13);
    for (float f : much) { uint32_t raw; memcpy(&raw, &f, 4); oscWord(m, raw); }
    tellEngine(m);
}

inline void App::ask() {
    askedAt = now();
    choose();
    auto message = [](std::string start, std::initializer_list<uint32_t> numbers) { for (uint32_t n : numbers) oscWord(start, n); return start; };
    const std::string levels = message(std::string("/c_getn\0,ii\0", 12), {15600, 16});
    const std::string points = message(std::string("/b_getn\0,iii\0\0\0\0", 16), {262143, 0, POINTS});
    std::string m("#bundle\0\0\0\0\0\0\0\0\1", 16);            // both at the same moment
    for (const std::string& each : {levels, points}) { oscWord(m, uint32_t(each.size())); m += each; }
    tellEngine(m);
}

inline void App::tellEngine(const std::string& m) const {
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(57110);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(scsynth, m.data(), m.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
}

// "/c_setn" ,iif...: first bus, count, values. "/b_setn" ,iiif...: buffer, first, count, values.
inline bool App::hearMeters(const uint8_t* p, size_t n) {
    const bool points = n > 16 && memcmp(p, "/b_setn", 8) == 0;
    if (!points && (n <= 16 || memcmp(p, "/c_setn", 8) != 0)) return false;
    size_t at = 8 + ((strnlen(reinterpret_cast<const char*>(p) + 8, n - 8) + 4) & ~size_t(3)) + (points ? 12 : 8);
    std::vector<float> all;
    for (; at + 4 <= n; at += 4) {
        uint32_t raw;
        memcpy(&raw, p + at, 4);
        raw = ntohl(raw);
        float f;
        memcpy(&f, &raw, 4);
        all.push_back(std::isfinite(f) ? f : 0);
    }
    if (!points) {
        for (size_t i = 0; i < 12 && i < all.size(); i++) levels[i] = all[i];
        if (all.size() > 12) written = int(all[12]);
        if (all.size() > 15) hearLoudness(all[13], all[14], all[15]);
        return true;
    }
    if (all.size() != size_t(POINTS)) return true;
    // In the order they were heard, leaving out where old meets new
    wave.clear();
    for (int i = 16; i < POINTS; i++) wave.push_back(all[size_t(written + i) % size_t(POINTS)]);
    float most = 0;
    for (float f : wave) most = std::max(most, std::fabs(f));
    if (most > 0.001f) loudAt = now();
    peak = std::max(double(most), peak * 0.9);
    if (page == SOUND_PAGE) analyse();
    return true;
}

// How much of each frequency is in the wave. It falls slower than it rises.
inline void App::analyse() {
    std::vector<std::complex<float>> f(size_t(POINTS), 0);
    for (size_t i = 0; i < wave.size(); i++) f[i] = wave[i] * (.5f - .5f * std::cos(2 * float(M_PI) * float(i) / float(wave.size())));
    Landscape::transform(f);
    for (size_t i = 0; i < spectrum.size(); i++) {
        const float loud = 20 * std::log10(std::abs(f[i]) * 4 / POINTS + 1e-6f);
        spectrum[i] = std::max(std::clamp((loud + 66) / 54, 0.f, 1.f), spectrum[i] * .8f);
    }
}

inline double App::heardAround(double hz) const {
    const double at = hz / 12000 * POINTS;
    const size_t i = size_t(at);
    if (now() - loudAt > .4 || i + 1 >= spectrum.size()) return 0;
    return spectrum[i] + (spectrum[i + 1] - spectrum[i]) * (at - double(i));
}

// The wave from left to right, held still by starting where it goes up. False when there is silence.
template <class Fill> bool App::trace(const Fill& fill, int x, int middle, int width, int high, int thick, uint32_t colour) const {
    if (now() - loudAt > 0.4 || wave.empty()) return false;
    const size_t need = std::min(size_t(width), wave.size() * 3 / 4);
    size_t from = 0;
    for (size_t i = 1; i + need < wave.size(); i++) if (wave[i - 1] <= 0 && wave[i] > 0) { from = i; break; }
    int before = 0;
    for (int i = 0; i < width; i++) {
        const double at = double(i) * double(need - 1) / width;
        const size_t k = from + size_t(at);
        const double v = wave[k] + (wave[std::min(k + 1, wave.size() - 1)] - wave[k]) * (at - std::floor(at));
        const int y = middle - int(std::lround(std::tanh(v * 2.5) * high));
        if (!i) before = y;
        fill(x + i, std::min(before, y) - thick / 2, 1, std::abs(y - before) + thick, colour);
        before = y;
    }
    return true;
}
