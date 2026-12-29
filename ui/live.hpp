// The eight knobs. A line such as "lpf knob 1 200 to 4000 at 900" lets one of
// them move a value.
//
// Notes are sent ahead of time, which would make a knob feel slow. So the filters
// and the modules of a sound don't get a number but the name of a control bus of
// the sound engine, and turning a knob sets that bus at once, also for notes that
// are already sounding.

#pragma once

#include "pattern.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

// From one value to another. Far apart, such as 200 to 4000, it goes by ratio.
struct Range {
    double low = 0, high = 1;

    bool byRatio() const { return low > 0 && high > 0 && std::max(low / high, high / low) >= 10; }
    double value(double at) const { return byRatio() ? low * std::pow(high / low, at) : low + at * (high - low); }
    double place(double v) const {
        if (low == high) return 0;
        if (byRatio()) return std::clamp(std::log(std::max(v, 1e-9) / low) / std::log(high / low), 0.0, 1.0) + 0.0;   // never -0
        return std::clamp((v - low) / (high - low), 0.0, 1.0);
    }
    bool operator==(const Range& o) const { return low == o.low && high == o.high; }
};

class Knobs {
public:
    static constexpr int COUNT = 8;
    static constexpr size_t MOST = 256;        // uses, and buses
    // Near the end of the 16384 buses there are, as SuperDirt counts from 0. The
    // sound engine smooths what is set at SET and puts it at FIRST_BUS, see synths.scd.
    static constexpr int FIRST_BUS = 16000, SET = 15700;

    struct Bus { int number; double value; };  // where to set it

    // What a bus holds: the value, how far a dial is turned (0 to 1), or a
    // volume as the "amp" of SuperDirt, which can't move its "gain" in a note.
    enum Kind { VALUE, DIAL, VOLUME };

    double at(int knob) const { std::lock_guard<std::mutex> hold(lock); return places[size_t(knob)]; }
    void put(int knob, double place) { std::lock_guard<std::mutex> hold(lock); places[size_t(knob)] = std::clamp(place, 0.0, 1.0); }

    // One way a knob is used, by number. The same way has the same number. -1 when there are too many.
    int use(int knob, Range r) {
        std::lock_guard<std::mutex> hold(lock);
        for (size_t i = 0; i < uses.size(); i++) if (uses[i].knob == knob && uses[i].range == r) return int(i);
        if (uses.size() >= MOST) return -1;
        uses.push_back({knob, r});
        return int(uses.size()) - 1;
    }
    double value(int use) const { std::lock_guard<std::mutex> hold(lock); return valueOf(use); }

    // The bus to read, or -1. For a dial, with its ends.
    int bus(int use, Kind kind = VALUE, Range of = {}, bool byRatio = false) {
        std::lock_guard<std::mutex> hold(lock);
        if (use < 0) return -1;
        for (size_t i = 0; i < buses.size(); i++) {
            const Line& b = buses[i];
            if (b.use == use && b.kind == kind && (kind != DIAL || (b.of == of && b.byRatio == byRatio))) return FIRST_BUS + int(i);
        }
        if (buses.size() >= MOST) return -1;
        buses.push_back({use, kind, of, byRatio});
        return FIRST_BUS + int(buses.size()) - 1;
    }

    // The buses that the sound engine has not heard of yet.
    std::vector<Bus> fresh() {
        std::lock_guard<std::mutex> hold(lock);
        std::vector<Bus> all;
        for (; told < buses.size(); told++) all.push_back(standing(told));
        return all;
    }
    // All buses of one knob, or of every knob.
    std::vector<Bus> of(int knob = 0) const {
        std::lock_guard<std::mutex> hold(lock);
        std::vector<Bus> all;
        for (size_t i = 0; i < buses.size(); i++) if (!knob || uses[size_t(buses[i].use)].knob == knob) all.push_back(standing(i));
        return all;
    }

private:
    struct Use { int knob; Range range; };
    struct Line { int use; Kind kind; Range of; bool byRatio; };

    mutable std::mutex lock;
    std::array<double, COUNT + 1> places{};    // 1 to 8
    std::vector<Use> uses;
    std::vector<Line> buses;
    size_t told = 0;

    double valueOf(int use) const { const Use& u = uses[size_t(use)]; return u.range.value(places[size_t(u.knob)]); }
    Bus standing(size_t i) const {
        const Line& b = buses[i];
        double v = valueOf(b.use);
        if (b.kind == VOLUME) v = 0.4 * std::pow(std::clamp(v, 0.0, 2.0), 4);
        if (b.kind == DIAL) v = std::clamp(b.byRatio ? std::log(std::max(v, b.of.low) / b.of.low) / std::log(b.of.high / b.of.low)
                                             : (v - b.of.low) / (b.of.high - b.of.low), 0.0, 1.0);
        return {SET + int(i), v};
    }
};

inline Knobs knobs;

// What "global" does to everything together. A setting is a number, or one use of a knob.
struct Global {
    struct Setting { double number = 0; int live = -1; double value() const { return live < 0 ? number : knobs.value(live); } };
    // In the order of the buses that bench/transport.scd reads, from 15640 on.
    enum Word { COMPRESS, ATTACK, RELEASE, LOW, MID, HIGH, COUNT };
    static constexpr const char* WORDS[] = {"compress", "attack", "release", "low", "mid", "high"};
    static constexpr int FIRST_BUS = 15640, NODE = 999;

    std::array<Setting, COUNT> all{Setting{0}, Setting{.02}, Setting{.2}, Setting{0}, Setting{0}, Setting{0}};
    bool present = false;                      // the code has one

    // Something is to be done, or a knob could do it at any moment.
    bool busy() const {
        for (Word w : {COMPRESS, LOW, MID, HIGH}) if (all[w].live >= 0 || all[w].number != 0) return true;
        return false;
    }
};

// "knob 1 200 to 4000 at 900" somewhere in a line of code.
struct KnobText {
    int knob = 0;
    Range range;
    bool ranged = false, placed = false;       // whether "to" and "at" are there
    double at = 0;
    size_t word = 0, from = 0, to = 0;         // of "knob"; of " at 900", or where it would go
    std::string wrong;                         // when it can't be read
    size_t wrongAt = 0;
};

// False without a knob in the line. Look at "wrong" too.
inline bool findKnob(const std::string& line, KnobText& k) {
    struct Piece { std::string text; size_t at; };
    std::vector<Piece> all;
    for (size_t i = 0; (i = line.find_first_not_of(' ', i)) != std::string::npos;) {
        size_t end = std::min(line.find(' ', i), line.size());
        all.push_back({line.substr(i, end - i), i});
        i = end;
    }
    size_t i = 1;
    while (i < all.size() && all[i].text != "knob") i++;
    if (i >= all.size()) return false;
    k = {};
    k.word = all[i].at;
    auto number = [&](size_t at, double& v) {
        if (at >= all.size()) return false;
        Atom a(all[at].text);
        v = a.number;
        return a.numeric;
    };
    auto fail = [&](const std::string& text, size_t at) { k.wrong = text; k.wrongAt = at < all.size() ? all[at].at : k.word; return true; };
    double n;
    if (!number(++i, n) || n != std::floor(n) || n < 1 || n > Knobs::COUNT) return fail("there are knobs 1 to 8, like: knob 1 200 to 4000", i);
    k.knob = int(n);
    size_t last = i++;
    if (number(i, k.range.low)) {
        if (i + 1 >= all.size() || all[i + 1].text != "to" || !number(i + 2, k.range.high)) return fail("a knob needs two ends, like: knob 1 200 to 4000", i);
        k.ranged = true;
        last = i + 2;
        i += 3;
    }
    k.from = k.to = all[last].at + all[last].text.size();
    if (i < all.size() && all[i].text == "at") {
        if (!number(i + 1, k.at)) return fail("at needs a number, like: at 900", i);
        k.placed = true;
        k.to = all[i + 1].at + all[i + 1].text.size();
    }
    return true;
}
