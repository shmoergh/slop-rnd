// The picture of a sample: a landscape with its slices, the loudness with the
// two ends to drag, how many pieces to cut it into, and the steps that play them.

#pragma once

#include "sample.hpp"
#include "schematic.hpp"

struct ScanView {
    std::string title;
    double from = 0, to = 1;                   // the piece in use
    int pieces = 8, picked = -1;
    std::vector<int> steps;                    // 16 of them, -1 for silence
    std::string stepsNote;                     // instead of the steps
    std::string offer;                         // a button to use this sample
    std::vector<double> heads;                 // what is being played right now, 0 to 1
    std::vector<bool> lit = std::vector<bool>(16);
};

class Scanner {
public:
    using Writer = Schematic::Writer;
    enum Zone { NOTHING, OFFER, SLICE, BEGIN, END, PIECES, STEP };
    struct Spot { Zone zone; int index; };

    static constexpr int WIDTH = 798, LAND = 130, DEEP = 290, STRIP = 500, TALL = 40, CUTS = 556, STEPS = 612, CELL = 76;
    static const std::vector<int>& cuts() { static const std::vector<int> all{2, 4, 8, 16, 32}; return all; }

    static double left(double d) { return 170 - 140 * d; }
    static double wide(double d) { return 458 + 280 * d; }
    // The place in the sample at a point.
    static double place(int x, int y) {
        double d = std::clamp(double(y - LAND) / DEEP, 0.0, 1.0);
        return std::clamp((x - left(d)) / wide(d), 0.0, 1.0);
    }

    static Spot at(const ScanView& v, int x, int y) {
        if (y < 56) return {!v.offer.empty() && x > WIDTH - 200 ? OFFER : NOTHING, 0};
        if (y < STRIP - TALL - 4 || (y < CUTS - 8 && v.pieces > 0)) {
            const double u = place(x, y), a = std::fabs(u - v.from) * wide(1), b = std::fabs(u - v.to) * wide(1);
            if (y >= STRIP - TALL - 4 && std::min(a, b) < 44) return {a < b || (a == b && u < v.from) ? BEGIN : END, 0};
            if (u < v.from || u >= v.to) return {NOTHING, 0};
            return {SLICE, std::clamp(int((u - v.from) / (v.to - v.from) * v.pieces), 0, v.pieces - 1)};
        }
        if (y >= CUTS - 8 && y < CUTS + 48) {
            int i = (x - 170) / 122;
            return {x >= 170 && i < int(cuts().size()) ? PIECES : NOTHING, i};
        }
        if (y >= STEPS && v.stepsNote.empty()) return {STEP, std::clamp((x - 30) / 93, 0, 7) + (y >= STEPS + CELL + 6 ? 8 : 0)};
        return {NOTHING, 0};
    }

    static void draw(Canvas& c, const Landscape& l, const ScanView& v, const Writer& write) {
        c.fill(0, 0, c.width, c.height, BACK);
        write(c, 30, 10, v.title, BRIGHT, true);
        if (!v.offer.empty()) {
            c.frame(WIDTH - 178, 2, 148, 44, 1, PALETTE[DIM]);
            c.corners(WIDTH - 178, 2, 148, 44, 12, 3, PALETTE[BRIGHT]);
            write(c, WIDTH - 104 - int(v.offer.size()) * 7, 10, v.offer, BRIGHT, true);
        }
        c.corners(14, 54, WIDTH - 28, 494, 30, 3, PALETTE[DIM]);

        const double size = (v.to - v.from) / std::max(v.pieces, 1);
        auto colour = [&](double u, uint32_t usual) {
            if (u < v.from || u > v.to) return FAINT;
            return v.picked >= 0 && int((u - v.from) / size) == v.picked ? PALETTE[BRIGHT] : usual;
        };

        // From the back to the front, each row hiding what is behind it.
        for (int r = Landscape::ROWS - 1; r >= 0; r--) {
            const double d = 1 - double(r) / (Landscape::ROWS - 1), x0 = left(d), w = wide(d);
            const int base = LAND + int(d * DEEP), tall = int(60 + 45 * d);
            const uint32_t usual = PALETTE[d < .35 ? DIM : AMBER];
            int before = base;
            for (int x = 0; x <= int(w); x++) {
                const double u = x / w, at = std::min(u * Landscape::COLUMNS, Landscape::COLUMNS - 1.001);
                const int i = int(at);
                const double h = l.at(i, r) + (l.at(i + 1, r) - l.at(i, r)) * (at - i);
                const int y = base - int(h * tall);
                c.fill(int(x0) + x, y, 1, base + 2 - y, BACK);
                c.fill(int(x0) + x, std::min(before, y), 1, std::abs(y - before) + 2, colour(u, usual));
                before = y;
            }
            for (double u : v.heads) c.fill(int(x0 + u * w) - 3, base - int(l.at(std::min(int(u * Landscape::COLUMNS), Landscape::COLUMNS - 1), r) * tall) - 3, 7, 7, PALETTE[BRIGHT]);
        }

        // The slices
        for (int i = 0; i <= v.pieces; i++) {
            const double u = v.from + i * size;
            const bool chosen = v.picked >= 0 && (i == v.picked || i == v.picked + 1);
            for (int k = 0; k < 24; k++) {
                const double a = k / 24., b = a + .5 / 24;
                c.line(left(a) + u * wide(a), LAND + a * DEEP, left(b) + u * wide(b), LAND + b * DEEP, chosen ? 3 : 2, chosen ? PALETTE[ORANGE] : EMBER);
            }
        }
        for (int i = 0; i < v.pieces && size * wide(1) > 30; i++) {
            const std::string n = std::to_string(i);
            write(c, int(left(1) + (v.from + (i + .5) * size) * wide(1)) - int(n.size()) * 7, LAND + DEEP + 6, n, i == v.picked ? ORANGE : DIM, i == v.picked);
        }

        // The loudness, and its two ends
        for (int x = 0; x < int(wide(1)); x += 4) {
            const double u = x / wide(1);
            const int h = 1 + int(l.peaks[size_t(u * Landscape::COLUMNS)] * TALL);
            c.fill(int(left(1)) + x, STRIP - h, 3, 2 * h, colour(u, PALETTE[DIM]));
        }
        for (double u : v.heads) c.fill(int(left(1) + u * wide(1)) - 1, STRIP - TALL - 4, 3, 2 * TALL + 8, PALETTE[BRIGHT]);
        for (int end = 0; end < 2; end++) {
            const int x = int(left(1) + (end ? v.to : v.from) * wide(1));
            c.fill(x - 1, STRIP - TALL - 6, 3, 2 * TALL + 12, PALETTE[ORANGE]);
            c.fill(end ? x - 14 : x, STRIP + TALL - 8, 15, 15, PALETTE[ORANGE]);
        }

        write(c, 30, CUTS + 6, "cut into", DIM, false);
        for (size_t i = 0; i < cuts().size(); i++) {
            const bool here = cuts()[i] == v.pieces;
            const int x = 170 + int(i) * 122;
            c.frame(x, CUTS, 108, 40, 1, FAINT);
            if (here) c.corners(x, CUTS, 108, 40, 12, 3, PALETTE[BRIGHT]);
            const std::string n = std::to_string(cuts()[i]);
            write(c, x + 54 - int(n.size()) * 7, CUTS + 6, n, here ? BRIGHT : AMBER, here);
        }

        if (!v.stepsNote.empty()) { write(c, 30, STEPS + 40, v.stepsNote, DIM, false); return; }
        for (int i = 0; i < 16; i++) {
            const int x = 30 + i % 8 * 93, y = STEPS + i / 8 * (CELL + 10), piece = v.steps[size_t(i)];
            const bool on = piece >= 0, lit = v.lit[size_t(i)];
            if (lit) c.fill(x, y, 87, CELL, PALETTE[AMBER]);
            c.frame(x, y, 87, CELL, 1, i % 4 == 0 ? PALETTE[DIM] : FAINT);
            if (on && !lit) c.corners(x, y, 87, CELL, 12, 3, PALETTE[AMBER]);
            if (!on) { c.fill(x + 41, y + CELL / 2 - 2, 5, 5, i % 4 == 0 ? PALETTE[DIM] : FAINT); continue; }
            const std::string n = std::to_string(piece);
            if (lit) c.fill(x + 43 - int(n.size()) * 7 - 4, y + CELL / 2 - 16, int(n.size()) * 14 + 8, 32, BACK);
            write(c, x + 43 - int(n.size()) * 7, y + CELL / 2 - 14, n, BRIGHT, true);
        }
    }
};
