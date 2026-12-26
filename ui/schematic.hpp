// The picture of a synth: its modules, the wires between them, and what each
// of them is doing. It only draws and says what is where; main.cpp handles the
// fingers and changes the code.

#pragma once

#include "patch.hpp"

static const uint32_t BACK = 0x0A0600, FAINT = 0x3C2600, EMBER = 0x5A1E08;
// Orange is only for what moves something else.
enum Colour : uint8_t { DIM, AMBER, BRIGHT, ORANGE };
static const uint32_t PALETTE[] = {0x8C5800, 0xE89600, 0xFFC850, 0xFF5A1F};

// One colour over another, the more the closer to 1.
static uint32_t blend(uint32_t under, uint32_t over, double amount) {
    uint32_t c = 0;
    for (int shift : {16, 8, 0}) {
        const double a = under >> shift & 255, b = over >> shift & 255;
        c |= uint32_t(std::lround(a + (b - a) * std::clamp(amount, 0.0, 1.0))) << shift;
    }
    return c;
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

// The last note of the synth, to show what it does to the modules.
struct Live {
    double age = 1e9, held = 0.5, bars = 0, speed = 0.5;     // bars: the place in the music now
};

class Schematic {
public:
    using Writer = std::function<void(Canvas&, int, int, const std::string&, Colour, bool)>;
    struct Box { std::string id; int x, y, w, h, column; };

    std::vector<Box> boxes;

    const Box* find(const std::string& id) const {
        for (const Box& b : boxes) if (b.id == id) return &b;
        return nullptr;
    }
    // The module at a point, "+" for the empty place, or nothing.
    std::string at(int x, int y) const {
        for (const Box& b : boxes) if (x >= b.x - 8 && x < b.x + b.w + 8 && y >= b.y - 8 && y < b.y + b.h + 8) return b.id;
        return "";
    }

    // Sources on top, the way of the sound down the middle, movers at the
    // sides, next to what they move if there is room.
    void arrange(const Patch& patch, int width, int height) {
        boxes.clear();
        std::vector<const Module*> sources, movers, chain = patch.chain();
        for (const Module& m : patch.modules) {
            if (m.is(Kind::SOURCE)) sources.push_back(&m);
            if (m.is(Kind::MOVER)) movers.push_back(&m);
        }
        sourceRows = int(sources.size() + 2) / 3;
        int down = std::max(int(chain.size()), int(movers.size() + 2) / 2), rows = sourceRows + down;
        gap = rows > 7 ? 18 : 30;
        const int w = 226, tall = std::clamp((height - 16 - (rows - 1) * gap) / rows, 34, 158);
        const int columns[] = {20, (width - w) / 2, width - 20 - w};
        const int top = 8 + std::min(20, (height - 16 - rows * tall - (rows - 1) * gap) / 2);
        lanes[0] = (columns[0] + w + columns[1]) / 2;
        lanes[1] = (columns[1] + w + columns[2]) / 2;
        auto place = [&](const std::string& id, int column, int row) {
            boxes.push_back({id, columns[column], top + row * (tall + gap), w, tall, column});
        };
        for (size_t i = 0; i < sources.size(); i++) {
            size_t row = i / 3, inRow = std::min<size_t>(3, sources.size() - row * 3), k = i % 3;
            place(sources[i]->id, inRow == 1 ? 1 : inRow == 2 ? int(k) * 2 : int(k), int(row));
        }
        for (size_t i = 0; i < chain.size(); i++) place(chain[i]->id, 1, sourceRows + int(i));
        std::vector<bool> taken(size_t(down) * 2);
        auto nearest = [&](int row) {
            int best = -1;
            for (int slot = 0; slot < down * 2; slot++)
                if (!taken[size_t(slot)] && (best < 0 || std::abs(slot / 2 - row) < std::abs(best / 2 - row))) best = slot;
            taken[size_t(best)] = true;
            return best;
        };
        for (const Module* m : movers) {
            int row = down / 2;
            for (size_t i = chain.size(); i-- > 0;) if (follows(*chain[i], m->id)) row = int(i);
            int slot = nearest(row);
            place(m->id, slot % 2 * 2, sourceRows + slot / 2);
        }
        int slot = nearest(down);
        place("+", slot % 2 * 2, sourceRows + slot / 2);
    }

    void draw(Canvas& c, const Patch& patch, const std::string& selected, const Live& live, double time, const Writer& write) const {
        c.fill(0, 0, c.width, c.height, BACK);
        for (int y = 20; y < c.height; y += 56) for (int x = 28; x < c.width; x += 56) c.fill(x, y, 3, 3, FAINT);
        const bool on = live.age >= 0 && live.age < live.held + 0.4;

        // The sound's own way
        auto chain = patch.chain();
        for (size_t i = 1; i < chain.size(); i++) {
            const Box *a = find(chain[i - 1]->id), *b = find(chain[i]->id);
            wire(c, {{a->x + a->w / 2, a->y + a->h}, {b->x + b->w / 2, b->y}}, false, on, time);
        }
        int nth = 0, sources = 0;
        for (const Module& m : patch.modules) sources += m.is(Kind::SOURCE);
        for (const Module& m : patch.modules) {
            if (!m.is(Kind::SOURCE)) continue;
            const Box *a = find(m.id), *b = find(patch.goesInto(m));
            int x = a->x + a->w / 2, y = a->y + a->h, bus = y + gap / 2, in = b->x + b->w / 2 + (2 * nth - sources + 1) * std::min(24, 160 / sources);
            nth++;
            if (b->y - y <= gap) { wire(c, {{x, y}, {x, bus}, {in, bus}, {in, b->y}}, false, on, time); continue; }
            int side = a->column == 2 ? 1 : 0, lane = lanes[side] + (side ? -5 : 5), enter = b->y + std::min(12, b->h / 3);
            wire(c, {{x, y}, {x, bus}, {lane, bus}, {lane, enter}, {side ? b->x + b->w : b->x, enter}}, false, on, time);
        }
        // What moves what
        nth = 0;
        for (const Module& m : patch.modules)
            for (const Position& p : m.dials)
                for (const Follow& f : p.follows) {
                    const Box *a = find(f.mover), *b = find(m.id);
                    int side = a->column == 2 ? 1 : 0, y = a->y + a->h / 2, lane = lanes[side] + (nth % 3 - 1) * 4;
                    int x = side ? a->x : a->x + a->w, enter = b->y + b->h / 2 + (nth % 3 - 1) * 9;
                    int other = b->column == 0 ? 0 : b->column == 2 ? 1 : side, edge = other ? (b->column == 2 ? b->x : b->x + b->w) : (b->column == 0 ? b->x + b->w : b->x);
                    nth++;
                    if (b->y == a->y) wire(c, {{x, y}, {lane, y}, {lane, enter}, {edge, enter}}, true, on, time);
                    else if (other == side) wire(c, {{x, y}, {lane, y}, {lane, enter}, {edge, enter}}, true, on, time);
                    else {
                        int across = b->y + b->h + gap / 2 + 5, far = lanes[other] + (nth % 3 - 1) * 4;
                        wire(c, {{x, y}, {lane, y}, {lane, across}, {far, across}, {far, enter}, {edge, enter}}, true, on, time);
                    }
                }

        for (const Box& b : boxes) {
            if (b.id == "+") {
                c.fill(b.x, b.y, b.w, b.h, BACK);
                c.corners(b.x, b.y, b.w, b.h, 14, 2, PALETTE[DIM]);
                write(c, b.x + b.w / 2 - 56, b.y + b.h / 2 - 14, "+ module", AMBER, false);
                continue;
            }
            const Module& m = *patch.find(b.id);
            const bool chosen = b.id == selected, mover = m.is(Kind::MOVER);
            const Colour colour = chosen ? BRIGHT : mover ? ORANGE : AMBER;
            c.fill(b.x, b.y, b.w, b.h, chosen ? 0x1C1200 : BACK);
            c.frame(b.x, b.y, b.w, b.h, 1, mover ? EMBER : FAINT);
            c.corners(b.x, b.y, b.w, b.h, 16, 3, PALETTE[colour]);
            std::string title = m.kind->word == "sample" ? m.dials[0].choice : b.id;
            title.resize(std::min<size_t>(title.size(), 15));
            write(c, b.x + 10, b.y + 3, title, colour, chosen);
            if (b.h >= 78) picture(c, patch, m, b.x + 14, b.y + 38, b.w - 28, b.h - 50, PALETTE[colour], live, time);
        }
    }

    // Where a dial stands right now, with everything that moves it, from 0 to 1.
    static double standing(const Patch& patch, const Module& m, size_t dial, const Live& live) {
        double a = m.kind->dials[dial].toAmount(m.dials[dial].value);
        for (const Follow& f : m.dials[dial].follows) if (const Module* mover = patch.find(f.mover)) a += f.amount * move(*mover, live);
        return std::clamp(a, 0.0, 1.0);
    }

private:
    int gap = 30, sourceRows = 1, lanes[2] = {0, 0};
    using Points = std::vector<std::pair<int, int>>;

    static bool follows(const Module& m, const std::string& mover) {
        for (const Position& p : m.dials) for (const Follow& f : p.follows) if (f.mover == mover) return true;
        return false;
    }

    static double envelope(const Module& m, size_t first, double age, double held) {
        double a = m.dials[first].value, d = m.dials[first + 1].value, s = m.dials[first + 2].value, r = m.dials[first + 3].value;
        double off = std::max(held, a + d);
        if (age < 0) return 0;
        if (age < a) return age / a;
        if (age < a + d) return s + (1 - s) * std::exp(-3 * (age - a) / d);
        if (age < off) return s;
        return age < off + r ? s * std::exp(-3 * (age - off) / r) : 0;
    }

    static double shape(const std::string& name, double x) {
        double t = x - std::floor(x);
        if (name == "tri") return std::fabs(t * 4 - 2) - 1;
        if (name == "saw") return t * 2 - 1;
        if (name == "square") return t < .5 ? 1 : -1;
        if (name == "random") { double v = std::sin(std::floor(x) * 78.233) * 43758.5453; return (v - std::floor(v)) * 2 - 1; }
        return std::sin(t * 2 * M_PI);
    }

    static double move(const Module& m, const Live& live) {
        if (live.age > 1e6) return 0;
        if (m.kind->word == "env") return envelope(m, 0, live.age, live.held);
        if (m.kind->word == "lfo") return shape(m.dials[1].choice, live.bars / m.dials[0].value);
        double x = live.bars / m.dials[0].value;
        return std::sin(x * 4.1) * .6 + std::sin(x * 7.3 + 1) * .4;
    }

    // Plugs at both ends, and signal running along it while there is any.
    static void wire(Canvas& c, const Points& p, bool mover, bool on, double time) {
        const uint32_t colour = PALETTE[mover ? ORANGE : on ? AMBER : DIM];
        int length = 0;
        for (size_t i = 1; i < p.size(); i++) {
            int x = std::min(p[i - 1].first, p[i].first), y = std::min(p[i - 1].second, p[i].second);
            int w = std::abs(p[i].first - p[i - 1].first), h = std::abs(p[i].second - p[i - 1].second);
            c.fill(x - 1, y - 1, w + 2, h + 2, colour);
            length += w + h;
        }
        for (auto& end : {p.front(), p.back()}) {
            c.fill(end.first - 5, end.second - 5, 10, 10, colour);
            c.fill(end.first - 3, end.second - 3, 6, 6, BACK);
        }
        if (!on || !length) return;
        for (int at = int(time * 160) % 56; at < length; at += 56) {
            int left = at;
            for (size_t i = 1; i < p.size(); i++) {
                int dx = p[i].first - p[i - 1].first, dy = p[i].second - p[i - 1].second, n = std::abs(dx) + std::abs(dy);
                if (left > n) { left -= n; continue; }
                if (n) c.fill(p[i - 1].first + dx * left / n - 4, p[i - 1].second + dy * left / n - 4, 8, 8, PALETTE[BRIGHT]);
                break;
            }
        }
    }

    static void picture(Canvas& c, const Patch& patch, const Module& m, int x, int y, int w, int h, uint32_t ink, const Live& live, double time) {
        const std::string& k = m.kind->word;
        auto now = [&](size_t dial) { return standing(patch, m, dial, live); };
        const bool on = live.age < live.held + 0.4;
        const double run = on ? time * .7 : 0, level = m.is(Kind::SOURCE) ? .25 + .75 * now(Patch::mainDial(m)) : 1;
        auto wave = [&](auto f) { c.curve(x, y, w, h, 3, ink, [&](double u) { return .5 + f(u) * .46 * level; }); };
        auto turn = [&](double u, double times) { double t = u * times + run; return t - std::floor(t); };
        if (k == "saw") wave([&](double u) { return turn(u, 3) * 2 - 1; });
        else if (k == "pulse") { double width = .05 + .9 * now(1); wave([&](double u) { return turn(u, 3) < width ? 1. : -1.; }); }
        else if (k == "tri") wave([&](double u) { return std::fabs(turn(u, 2.5) * 4 - 2) - 1; });
        else if (k == "sine") wave([&](double u) { return std::sin(turn(u, 2.5) * 2 * M_PI); });
        else if (k == "super") {
            double spread = now(1);
            for (int i = -1; i <= 1; i++) c.curve(x, y, w, h, 2, i ? PALETTE[DIM] : ink, [&](double u) { return .5 + (turn(u, 3 + i * spread) * 2 - 1) * .46 * level; });
        } else if (k == "fm") {
            double ratio = m.dials[1].value, depth = now(2) * 4;
            wave([&](double u) { return std::sin(turn(u, 2) * 2 * M_PI + depth * std::sin(u * 2 * ratio * 2 * M_PI + run)); });
        } else if (m.kind->ready) {                            // a closed box: we don't know what is in it
            double bend = m.dials.size() > 1 ? now(1) : .5;
            wave([&](double u) {
                double t = turn(u, 2) * 2 * M_PI;
                return (std::sin(t) + std::sin(t * 2 + bend * 3) * .6 + std::sin(t * 5 + bend * 7) * .35) / 1.7;
            });
            c.frame(x - 4, y - 4, w + 8, h + 8, 1, FAINT);
        } else if (k == "noise" || k == "sample") {
            int frame = on && k == "noise" ? int(time * 20) : 0;
            double from = k == "sample" ? m.dials[3].value : 0;
            for (int i = 0; i < w; i += 5) {
                double u = double(i) / w, r = std::sin((i + 1) * 12.9898 + frame * 3.1) * 43758.5453, v = (r - std::floor(r)) * level;
                if (k == "sample") v *= std::exp(-std::fmod(u * 4, 1) * 3);
                c.fill(x + i, y + h / 2 - int(v * h / 2), 3, int(v * h) + 1, u < from ? FAINT : ink);
            }
        } else if (k == "lpf" || k == "hpf" || k == "bpf") {
            double f = .08 + .84 * now(0), res = now(1);
            c.curve(x, y, w, h, 3, ink, [&](double u) {
                double peak = (.12 + .33 * res) * std::exp(-std::pow((u - f) * 14, 2)), flat = .5;
                if (k == "bpf") return .9 * std::exp(-std::pow((u - f) * (4 + res * 12), 2));
                bool passes = k == "lpf" ? u < f : u > f;
                return passes ? flat + peak : (flat + peak) * std::exp(-std::fabs(u - f) * 9);
            });
            for (int j = 0; j < h; j += 10) c.fill(x + int(f * w), y + j, 2, 5, m.dials[0].follows.empty() ? PALETTE[DIM] : PALETTE[ORANGE]);
        } else if (k == "drive") { double by = 1 + now(0) * 12; c.curve(x, y, w, h, 3, ink, [&](double u) { return .5 + .46 * std::tanh((u - .5) * 2 * by); }); }
        else if (k == "fold") { double by = 1 + now(0) * 7; c.curve(x, y, w, h, 3, ink, [&](double u) { return .5 + .46 * std::asin(std::sin((u - .5) * M_PI * by)) / (M_PI / 2); }); }
        else if (k == "crush") { double steps = std::pow(2, m.dials[0].value / 3); c.curve(x, y, w, h, 3, ink, [&](double u) { return .5 + .46 * std::round(std::sin(u * 2 * M_PI) * steps) / steps; }); }
        else if (k == "chorus") {
            double by = now(0);
            for (int i = 2; i >= 0; i--) c.curve(x, y, w, h, 2, i ? PALETTE[DIM] : ink, [&](double u) { return .5 + .4 * std::sin((u * 2 + i * by * .16) * 2 * M_PI); });
        } else if (k == "room") {
            int walls = 5, lit = on ? int(time * 8) % walls : -1;
            double size = .35 + .65 * m.dials[1].value;
            for (int i = 0; i < walls; i++) {
                double s = 1 - i * .19 * size;
                c.frame(x + int(w * (1 - s) / 2), y + int(h * (1 - s) / 2), int(w * s), int(h * s), 2, i == lit ? PALETTE[BRIGHT] : i / double(walls) < .2 + m.dials[0].value ? ink : FAINT);
            }
        } else if (k == "delay") {
            double v = m.dials[0].value, each = .06 + .24 * m.kind->dials[1].toAmount(m.dials[1].value);
            c.fill(x, y, 6, h, ink);
            for (double at = each; at < 1 && v > .03; at += each, v *= std::max(m.dials[2].value, .05)) c.fill(x + int(at * w), y + h - int(v * h), 6, int(v * h), ink);
        } else if (k == "env" || k == "out") {
            size_t first = k == "out";
            double a = m.dials[first].value, d = m.dials[first + 1].value, r = m.dials[first + 3].value;
            // Long and short times both have to fit.
            auto wide = [](double t) { return std::log1p(t * 20); };
            double held = .8, all = wide(a) + wide(d) + held + wide(r), top = k == "out" ? .3 + .7 * now(0) : 1, s = m.dials[first + 2].value;
            double px[] = {0, wide(a), wide(a) + wide(d), wide(a) + wide(d) + held, all}, py[] = {0, top, top * s, top * s, 0};
            for (int i = 1; i < 5; i++) c.line(x + px[i - 1] / all * w, y + h - py[i - 1] * h, x + px[i] / all * w, y + h - py[i] * h, 3, ink);
            for (int i = 1; i < 4; i++) c.fill(x + int(px[i] / all * w) - 5, y + h - int(py[i] * h) - 5, 10, 10, PALETTE[BRIGHT]);
            if (on) c.fill(x, y + h - int(envelope(m, first, live.age, live.held) * top * h) - 1, w, 2, PALETTE[DIM]);
        } else if (k == "lfo") {
            const std::string& name = m.dials[1].choice;
            c.curve(x, y, w, h, 3, ink, [&](double u) { return .5 + .44 * shape(name, u * 2); });
            double t = live.age > 1e6 ? 0 : live.bars / m.dials[0].value, u = std::fmod(t, 2) / 2;
            c.fill(x + int(u * w) - 5, y + h - int((.5 + .44 * shape(name, t)) * h) - 5, 10, 10, PALETTE[BRIGHT]);
        } else if (k == "drift") {
            auto at = [](double t) { return .5 + .26 * std::sin(t * 4.1) + .18 * std::sin(t * 7.3 + 1); };
            double t = live.age > 1e6 ? 0 : live.bars / m.dials[0].value;
            c.curve(x, y, w, h, 3, ink, [&](double u) { return at(t + u * 2 - 1); });
            c.fill(x + w / 2 - 5, y + h - int(at(t) * h) - 5, 10, 10, PALETTE[BRIGHT]);
        }
    }
};
