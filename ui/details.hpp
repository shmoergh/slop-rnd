// What everything is drawn with: the colours, a canvas, and small things such as
// stripes, plates and signs, which go on a canvas or on the text. "fill" is what draws a box there: x, y, width, height and colour.

#pragma once

#include "patch.hpp"

static const uint32_t BACK = 0x0A0600, FAINT = 0x3C2600, EMBER = 0x5A1E08;
// Orange is only for what moves something else.
enum Colour : uint8_t { DIM, AMBER, BRIGHT, ORANGE, DARK };
static const uint32_t PALETTE[] = {0x8C5800, 0xE89600, 0xFFC850, 0xFF5A1F, BACK};

// One colour over another, the more the closer to 1.
static uint32_t blend(uint32_t under, uint32_t over, double amount) {
    uint32_t c = 0;
    for (int shift : {16, 8, 0}) {
        const double a = under >> shift & 255, b = over >> shift & 255;
        c |= uint32_t(std::lround(a + (b - a) * std::clamp(amount, 0.0, 1.0))) << shift;
    }
    return c;
}

// How things move: gently at both ends, or at once and then slower and slower.
inline double soft(double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); }
inline double landing(double x) { x = 1 - std::clamp(x, 0.0, 1.0); return 1 - x * x * x; }

// Which of 64 big pixels turn first when something fades, from 0 to 1.
inline double dither(int i, int j) {
    static const int BAYER[8][8] = {{0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
                                    {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25}, {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};
    return (BAYER[j & 7][i & 7] + .5) / 64;
}

// A picture to draw freely in, for what the text grid cannot show.
struct Canvas {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;

    void resize(int w, int h) { width = w; height = h; pixels.assign(size_t(w) * h, BACK); }
    void fill(int x, int y, int w, int h, uint32_t colour) {
        int x0 = std::max(x, 0), x1 = std::min(x + w, width);
        for (int j = std::max(y, 0); j < std::min(y + h, height) && x0 < x1; j++)
            std::fill(pixels.begin() + size_t(j) * width + x0, pixels.begin() + size_t(j) * width + x1, colour);
    }
    void frame(int x, int y, int w, int h, int thick, uint32_t colour) {
        fill(x, y, w, thick, colour);
        fill(x, y + h - thick, w, thick, colour);
        fill(x, y, thick, h, colour);
        fill(x + w - thick, y, thick, h, colour);
    }
    void corners(int x, int y, int w, int h, int arm, int thick, uint32_t colour) {
        for (int cx : {x, x + w - arm}) for (int cy : {y, y + h - thick}) fill(cx, cy, arm, thick, colour);
        for (int cx : {x, x + w - thick}) for (int cy : {y, y + h - arm}) fill(cx, cy, thick, arm, colour);
    }
    void line(double x0, double y0, double x1, double y1, int thick, uint32_t colour) {
        int n = int(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0))) + 1;
        for (int i = 0; i <= n; i++)
            fill(int(x0 + (x1 - x0) * i / n) - thick / 2, int(y0 + (y1 - y0) * i / n) - thick / 2, thick, thick, colour);
    }
    // A curve through f(0..1) = 0..1, from the bottom of a box up.
    template <class F> void curve(int x, int y, int w, int h, int thick, uint32_t colour, F f) {
        int before = 0;
        for (int i = 0; i <= w; i++) {
            int now = y + h - int(std::clamp(double(f(double(i) / w)), 0.0, 1.0) * h);
            if (!i) before = now;
            fill(x + i, std::min(before, now) - thick / 2, 1, std::abs(now - before) + thick, colour);
            before = now;
        }
    }
};

template <class Fill> void stripes(const Fill& fill, int x, int y, int w, int h, uint32_t colour, int step = 8, int thick = 4) {
    for (int j = 0; j < h; j++)
        for (int i = -((j + step * 100 - h) % step); i < w; i += step) {
            const int from = std::max(i, 0), to = std::min(i + thick, w);
            if (from < to) fill(x + from, y + h - 1 - j, to - from, 1, colour);
        }
}

// A very faint cross-hatch that sets a bar apart. It goes by the place on the
// screen, so that pieces of it fit together.
static const uint32_t HATCH = blend(BACK, FAINT, .5);
template <class Dot> void hatch(const Dot& dot, int x, int y, int w, int h) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if ((i + j) % 6 == 0 || (i - j + 6000) % 6 == 0) dot(i, j);
}

// Dark letters on a plate with one corner cut off. "small" writes 8 x 16 letters.
static int plateWidth(const std::string& s) { return int(s.size()) * 8 + 10; }
template <class Fill, class Small> void plate(const Fill& fill, const Small& small, int x, int y, const std::string& s, uint32_t colour, uint32_t ink = BACK) {
    const int w = plateWidth(s);
    for (int j = 0; j < 6; j++) fill(x, y + j, w - 6 + j, 1, colour);
    fill(x, y + 6, w, 12, colour);
    small(x + 4, y + 1, s, ink, true);
}

template <class Fill> void disc(const Fill& fill, int x, int y, int r, uint32_t colour) {
    for (int j = -r; j <= r; j++) {
        const int half = int(std::sqrt(r * r + r * .8 - j * j));
        fill(x - half, y + j, 2 * half + 1, 1, colour);
    }
}

// Four corners around something.
template <class Fill> void corners(const Fill& fill, int x, int y, int w, int h, int arm, int thick, uint32_t colour) {
    for (int cx : {x, x + w - arm}) for (int cy : {y, y + h - thick}) fill(cx, cy, arm, thick, colour);
    for (int cx : {x, x + w - thick}) for (int cy : {y, y + h - arm}) fill(cx, cy, thick, arm, colour);
}

// The scale of a dial, with longer marks at its ends and in the middle.
template <class Fill> void ruler(const Fill& fill, int x, int y, int w, uint32_t colour) {
    for (int i = 0; i <= 10; i++) fill(x + i * (w - 1) / 10, y, 1, i % 5 ? 5 : 8, colour);
}

// What a button does, 13 x 13.
enum Sign { RUN, PLAY, PAUSE, STOP, UNDO, MUTE, REMOVE, KEEP };
template <class Fill> void sign(const Fill& fill, Sign what, int x, int y, uint32_t c) {
    auto chevron = [&](int left) { for (int j = 0; j < 13; j++) fill(left + 6 - std::abs(j - 6), y + j, 3, 1, c); };
    if (what == RUN) { chevron(x - 1); chevron(x + 5); }
    else if (what == PLAY) for (int j = 0; j < 13; j++) fill(x, y + j, 1 + (6 - std::abs(j - 6)) * 11 / 6, 1, c);
    else if (what == PAUSE) { fill(x, y, 4, 13, c); fill(x + 8, y, 4, 13, c); }
    else if (what == STOP) fill(x, y + 1, 11, 11, c);
    else if (what == MUTE) stripes(fill, x, y + 1, 13, 11, c, 5, 2);
    else if (what == KEEP) { fill(x, y + 5, 13, 3, c); fill(x + 5, y, 3, 13, c); }
    else if (what == REMOVE) for (int j = 0; j < 11; j++) { fill(x + j, y + 1 + j, 2, 1, c); fill(x + 10 - j, y + 1 + j, 2, 1, c); }
    else {
        for (int j = 0; j < 9; j++) fill(x + std::abs(j - 4), y + j, 2, 1, c);
        fill(x + 1, y + 3, 9, 2, c);
        fill(x + 10, y + 4, 2, 6, c);
        fill(x + 5, y + 10, 6, 2, c);
    }
}

// A ring that is open at the top, with a line in the gap. x and y are its middle.
template <class Fill> void powerSign(const Fill& fill, int x, int y, int radius, int thick, uint32_t c) {
    for (int j = -radius; j <= radius; j++)
        for (int i = -radius; i <= radius; i++) {
            const double far = std::hypot(i, j);
            if (far <= radius && far > radius - thick && (j > 0 || std::abs(i) > radius * .55)) fill(x + i, y + j, 1, 1, c);
        }
    fill(x - thick / 2, y - radius - thick / 2, thick, radius + thick / 2, c);
}

// 30, 4K or 2.2K
inline std::string shortNumber(double v) {
    if (std::fabs(v) < 1000) return writeNumber(v);
    char s[24];
    snprintf(s, sizeof s, std::fmod(v, 1000) == 0 || std::fabs(v) >= 10000 ? "%.0fK" : "%.1fK", v / 1000);
    return s;
}

inline std::string upper(std::string s) {
    for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32);
    return s;
}
