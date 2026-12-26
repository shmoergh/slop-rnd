// Patterns: music as a function of time.
//
// A pattern is asked for a span of time, counted in bars, and answers with the
// events in it. Nothing is stored or played here. Transformations wrap one
// pattern in another that asks it about a different time, or changes what it
// answers. The idea comes from TidalCycles.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// ---------------------------------------------------------------- Time

// Exact fractions, so that thirds of a bar add up to a whole one.
struct Frac {
    int64_t n = 0, d = 1;

    Frac() = default;
    Frac(int64_t whole) : n(whole) {}
    Frac(int64_t top, int64_t bottom) { *this = make(top, bottom); }

    static Frac make(__int128 a, __int128 b) {
        if (b < 0) { a = -a; b = -b; }
        __int128 x = a < 0 ? -a : a, y = b;
        while (y) { __int128 r = x % y; x = y; y = r; }
        if (x > 1) { a /= x; b /= x; }
        Frac f;
        const __int128 most = __int128(1) << 60;
        if (a > most || a < -most || b > most) return of(double(a) / double(b));   // too fine to matter
        f.n = int64_t(a);
        f.d = int64_t(b);
        return f;
    }

    // The simplest fraction that is close enough.
    static Frac of(double x) {
        double rest = x;
        int64_t n0 = 0, d0 = 1, n1 = 1, d1 = 0;
        for (int i = 0; i < 30; i++) {
            double whole = std::floor(rest);
            if (std::fabs(whole) > 1e12) break;
            int64_t n2 = int64_t(whole) * n1 + n0, d2 = int64_t(whole) * d1 + d0;
            if (d2 > 1000000) break;
            n0 = n1; d0 = d1; n1 = n2; d1 = d2;
            if (std::fabs(double(n1) / double(d1) - x) < 1e-9) break;
            rest = 1 / (rest - whole);
        }
        Frac f;
        f.n = n1;
        f.d = d1 ? d1 : 1;
        return f;
    }

    double value() const { return double(n) / double(d); }
    int64_t floor() const { return n >= 0 ? n / d : -((-n + d - 1) / d); }
};

inline Frac operator+(Frac a, Frac b) { return Frac::make(__int128(a.n) * b.d + __int128(b.n) * a.d, __int128(a.d) * b.d); }
inline Frac operator-(Frac a, Frac b) { return Frac::make(__int128(a.n) * b.d - __int128(b.n) * a.d, __int128(a.d) * b.d); }
inline Frac operator*(Frac a, Frac b) { return Frac::make(__int128(a.n) * b.n, __int128(a.d) * b.d); }
inline Frac operator/(Frac a, Frac b) { return Frac::make(__int128(a.n) * b.d, __int128(a.d) * b.n); }
inline bool operator<(Frac a, Frac b) { return __int128(a.n) * b.d < __int128(b.n) * a.d; }
inline bool operator>(Frac a, Frac b) { return b < a; }
inline bool operator<=(Frac a, Frac b) { return !(b < a); }
inline bool operator>=(Frac a, Frac b) { return !(a < b); }
inline bool operator==(Frac a, Frac b) { return a.n == b.n && a.d == b.d; }
inline int64_t modulo(int64_t a, int64_t b) { return ((a % b) + b) % b; }

struct Span {
    Frac begin, end;
    bool empty() const { return end <= begin; }
};
inline Span overlap(Span a, Span b) { return {std::max(a.begin, b.begin), std::min(a.end, b.end)}; }

// ---------------------------------------------------------------- Events

// One value as it was typed: "909" is a number for one word, a name for another.
struct Atom {
    std::string word;
    double number = 0;
    bool numeric = false;
    int live = -1;                             // the use of a knob it comes from, see live.hpp

    Atom() = default;
    Atom(double v) : number(v), numeric(true) {}
    explicit Atom(const std::string& s) : word(s) {
        size_t digits = 0, dots = 0, i = !s.empty() && s[0] == '-';
        for (; i < s.size(); i++) {
            if (s[i] >= '0' && s[i] <= '9') digits++;
            else if (s[i] == '.') dots++;
            else return;
        }
        if (digits && dots <= 1) { numeric = true; number = strtod(s.c_str(), nullptr); }
    }
    bool off() const { return numeric ? number == 0 : word == "f"; }
};

using Controls = std::map<std::string, Atom>;

struct Place { int line, from, to; };          // where in the code something is written

struct Event {
    bool whole = true;                         // false for a movement, which has no start or end
    Span span;                                 // all of it
    Span part;                                 // what lies within the time asked about
    Atom atom;                                 // a plain value, until it is given a control name
    Controls controls;
    std::vector<Place> places;

    Frac onset() const { return whole ? span.begin : part.begin; }
    bool starts() const { return whole && span.begin == part.begin; }
};
using Events = std::vector<Event>;

// Stops code like "bd*999*999" before it can lock up the instrument.
struct TooMuch : std::runtime_error { TooMuch() : runtime_error("that is too much to play") {} };
inline thread_local int budget = 0;
inline void spend(int n = 1) { if ((budget -= n) < 0) throw TooMuch(); }

class Pattern {
public:
    using Query = std::function<Events(Span)>;

    bool constant = false;                     // one value that never changes
    Atom value;                                // that value
    bool moving = false;                       // a movement, with no rhythm of its own

    Pattern() = default;
    Pattern(Query q) : query(std::make_shared<const Query>(std::move(q))) {}
    Events operator()(Span s) const { return query && !s.empty() ? (*query)(s) : Events{}; }
    bool silent() const { return !query; }

private:
    std::shared_ptr<const Query> query;
};
using Change = std::function<Pattern(Pattern)>;

// ---------------------------------------------------------------- Basics

// Answers a question one bar at a time.
template <class F> Pattern perBar(F answer) {
    return Pattern([answer](Span s) {
        Events out;
        while (s.begin < s.end) {
            int64_t bar = s.begin.floor();
            Span piece{s.begin, std::min(s.end, Frac(bar + 1))};
            Events more = answer(piece, bar);
            if (out.empty()) out = std::move(more);
            else out.insert(out.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
            s.begin = piece.end;
        }
        return out;
    });
}

inline Pattern pure(const Atom& atom, std::vector<Place> places = {}) {
    Pattern p = perBar([=](Span s, int64_t bar) {
        spend();
        Event e;
        e.span = {bar, bar + 1};
        e.part = s;
        e.atom = atom;
        e.places = places;
        return Events{e};
    });
    p.constant = true;
    p.value = atom;
    return p;
}

// Something that moves all the time. A note takes the value at its start.
template <class F> Pattern movement(F f) {
    return Pattern([f](Span s) {
        spend();
        Event e;
        e.whole = false;
        e.span = e.part = s;
        e.atom = Atom(double(f(s.begin.value())));
        return Events{e};
    });
}

template <class In, class Out> Pattern withTime(const Pattern& p, In ask, Out answer) {
    return Pattern([=](Span s) {
        Events events = p({ask(s.begin), ask(s.end)});
        for (Event& e : events) {
            e.span = {answer(e.span.begin), answer(e.span.end)};
            e.part = {answer(e.part.begin), answer(e.part.end)};
        }
        return events;
    });
}

template <class F> Pattern withEvents(const Pattern& p, F f) {
    Pattern out([=](Span s) {
        Events events = p(s);
        for (Event& e : events) f(e);
        return events;
    });
    return out;
}

template <class F> Pattern filter(const Pattern& p, F keep) {
    return Pattern([=](Span s) {
        Events events = p(s);
        events.erase(std::remove_if(events.begin(), events.end(), [&](const Event& e) { return !keep(e); }), events.end());
        return events;
    });
}

inline Pattern fast(Frac k, const Pattern& p) {
    if (k.n <= 0) return {};
    if (k == Frac(1)) return p;
    return withTime(p, [k](Frac t) { return t * k; }, [k](Frac t) { return t / k; });
}
inline Pattern slow(Frac k, const Pattern& p) { return k.n <= 0 ? Pattern() : fast(Frac(1) / k, p); }
inline Pattern late(Frac by, const Pattern& p) {
    return withTime(p, [by](Frac t) { return t - by; }, [by](Frac t) { return t + by; });
}

inline Pattern stack(const std::vector<Pattern>& all) {
    if (all.size() == 1) return all[0];
    return Pattern([=](Span s) {
        Events out;
        for (const Pattern& p : all) for (Event& e : p(s)) out.push_back(std::move(e));
        return out;
    });
}

// Steps one after another within a bar. Each plays its own bar, squeezed.
struct Step { Pattern pattern; Frac weight = 1; };

inline Pattern sequence(const std::vector<Step>& steps) {
    if (steps.empty()) return {};
    if (steps.size() == 1) return steps[0].pattern;
    Frac total;
    for (const Step& s : steps) total = total + s.weight;
    std::vector<Span> slots;
    Frac at;
    for (const Step& s : steps) {
        Frac end = at + s.weight / total;
        slots.push_back({at, end});
        at = end;
    }
    return perBar([=](Span s, int64_t bar) {
        Events out;
        for (size_t i = 0; i < steps.size(); i++) {
            Frac begin = Frac(bar) + slots[i].begin, size = slots[i].end - slots[i].begin;
            Span asked = overlap(s, {begin, begin + size});
            if (asked.empty() || steps[i].pattern.silent()) continue;
            auto in = [&](Frac t) { return (t - begin) / size + Frac(bar); };
            auto back = [&](Frac t) { return (t - Frac(bar)) * size + begin; };
            for (Event& e : steps[i].pattern({in(asked.begin), in(asked.end)})) {
                e.span = {back(e.span.begin), back(e.span.end)};
                e.part = {back(e.part.begin), back(e.part.end)};
                out.push_back(std::move(e));
            }
        }
        return out;
    });
}

// Steps one after another, a bar each.
inline Pattern alternate(const std::vector<Step>& steps) {
    Frac total;
    for (const Step& s : steps) total = total + s.weight;
    return steps.size() == 1 ? steps[0].pattern : slow(total, sequence(steps));
}

// ---------------------------------------------------------------- Chance

// The same time always gives the same number, so asking twice is safe.
inline double chance(Frac t, int seed) {
    uint64_t x = uint64_t(std::llround(t.value() * 1048576)) * 0x9E3779B97F4A7C15ull + uint64_t(seed) * 0xD1B54A32D192ED03ull;
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return double((x ^ x >> 31) >> 11) / 9007199254740992.0;
}

inline Pattern drop(double amount, int seed, const Pattern& p) {
    return filter(p, [=](const Event& e) { return chance(e.onset(), seed) >= amount; });
}

inline double drift(double t, int seed) {      // smooth, a new direction every bar
    double bar = std::floor(t), x = t - bar, a = chance(Frac(int64_t(bar)), seed), b = chance(Frac(int64_t(bar) + 1), seed);
    return a + (b - a) * (x * x * (3 - 2 * x));
}

// ---------------------------------------------------------------- Combining

inline void addPlaces(Event& e, const Event& from) { e.places.insert(e.places.end(), from.places.begin(), from.places.end()); }

// Events of one pattern, each changed by what the other one says at its start.
template <class F> Pattern sample(const Pattern& p, const Pattern& other, F merge) {
    if (other.constant) {
        Event fixed;
        fixed.atom = other.value;
        return withEvents(p, [=](Event& e) { merge(e, fixed); });
    }
    return Pattern([=](Span s) {
        Events out;
        for (const Event& e : p(s)) {
            Frac at = e.onset(), end = e.whole ? e.span.end : e.part.end;
            for (const Event& o : other({at, std::min(end, Frac(at.floor() + 1))})) {
                if (!(o.part.begin == at)) continue;
                Event both = e;
                merge(both, o);
                addPlaces(both, o);
                out.push_back(std::move(both));
            }
        }
        return out;
    });
}

inline void mergeControls(Event& e, const Event& from) { for (auto& c : from.controls) e.controls[c.first] = c.second; }

// Two rhythms at once: a new event wherever either of them has one.
inline Pattern both(const Pattern& a, const Pattern& b) {
    return Pattern([=](Span s) {
        Events out, others = b(s);
        for (const Event& x : a(s))
            for (const Event& y : others) {
                Event e = x;
                e.part = overlap(x.part, y.part);
                if (e.part.empty()) continue;
                e.whole = x.whole || y.whole;
                e.span = x.whole && y.whole ? overlap(x.span, y.span) : x.whole ? x.span : y.span;
                mergeControls(e, y);
                addPlaces(e, y);
                out.push_back(std::move(e));
            }
        return out;
    });
}

// Lets a setting such as the 2 of "fast 2" be a pattern itself.
using Setter = std::function<Pattern(const std::vector<Atom>&)>;
inline Pattern settings(const std::vector<Pattern>& args, const Setter& make, std::vector<Atom> known = {}) {
    while (known.size() < args.size() && args[known.size()].constant) known.push_back(args[known.size()].value);
    if (known.size() == args.size()) return make(known);
    Pattern next = args[known.size()];
    return Pattern([=](Span s) {
        Events out;
        for (const Event& o : next(s)) {
            std::vector<Atom> more = known;
            more.push_back(o.atom);
            for (Event& e : settings(args, make, more)(o.part)) { addPlaces(e, o); out.push_back(std::move(e)); }
        }
        return out;
    });
}

// ---------------------------------------------------------------- Changes

inline Pattern reverse(const Pattern& p) {
    return perBar([=](Span s, int64_t bar) {
        Frac mirror = Frac(2 * bar + 1);
        Events events = p({mirror - s.end, mirror - s.begin});
        for (Event& e : events) {
            e.span = {mirror - e.span.end, mirror - e.span.begin};
            e.part = {mirror - e.part.end, mirror - e.part.begin};
        }
        return events;
    });
}

// Chooses per bar between a pattern and its changed version.
template <class F> Pattern whenBar(const Pattern& p, const Pattern& changed, F test) {
    return perBar([=](Span s, int64_t bar) { return test(bar) ? changed(s) : p(s); });
}

inline Frac position(const Event& e) { Frac t = e.onset(); return t - Frac(t.floor()); }

inline Pattern swing(int n, Frac amount, const Pattern& p) {
    Pattern slowed = slow(n, p);
    Pattern early = filter(slowed, [](const Event& e) { return position(e) < Frac(1, 2); });
    Pattern shifted = filter(slowed, [](const Event& e) { return position(e) >= Frac(1, 2); });
    return fast(n, stack({early, late(amount, shifted)}));
}

// Cuts every event into n, and tells each piece which one it is.
template <class F> Pattern cutUp(int n, const Pattern& p, F each) {
    return Pattern([=](Span s) {
        Events out;
        for (const Event& e : p(s)) {
            if (!e.whole) continue;
            Frac size = (e.span.end - e.span.begin) / Frac(n);
            for (int i = 0; i < n; i++) {
                Event piece = e;
                piece.span = {e.span.begin + size * Frac(i), e.span.begin + size * Frac(i + 1)};
                piece.part = overlap(e.part, piece.span);
                if (piece.part.empty()) continue;
                spend();
                each(piece, i);
                out.push_back(std::move(piece));
            }
        }
        return out;
    });
}

inline double numberOr(const Controls& c, const char* name, double other) {
    auto it = c.find(name);
    return it != c.end() && it->second.numeric ? it->second.number : other;
}

// Keeps piece i of n of the sample.
inline void narrow(Event& e, int i, int n) {
    double from = numberOr(e.controls, "begin", 0), to = numberOr(e.controls, "end", 1), size = (to - from) / n;
    e.controls["begin"] = Atom(from + size * i);
    e.controls["end"] = Atom(from + size * (i + 1));
}

// Plays the n equal slots of a bar in another order.
template <class F> Pattern reorder(int n, const Pattern& p, F source) {
    return perBar([=](Span s, int64_t bar) {
        Events out;
        for (int i = 0; i < n; i++) {
            Span slot = overlap(s, {Frac(bar) + Frac(i, n), Frac(bar) + Frac(i + 1, n)});
            if (slot.empty()) continue;
            int from = source(bar, i);
            Frac shift(i - from, n);
            for (Event& e : p({slot.begin - shift, slot.end - shift})) {
                if (e.whole && e.span.begin < Frac(bar) + Frac(from, n)) continue;   // began in the slot before
                e.span = {e.span.begin + shift, e.span.end + shift};
                e.part = {e.part.begin + shift, e.part.end + shift};
                out.push_back(std::move(e));
            }
        }
        return out;
    });
}

// Bjorklund's way to spread k hits evenly over n steps.
inline std::vector<bool> euclid(int k, int n) {
    if (n <= 0) return {};
    bool inverted = k < 0;
    k = std::min(std::abs(k), n);
    std::vector<std::vector<bool>> a(size_t(k), {true}), b(size_t(n - k), {false});
    while (!a.empty() && b.size() > 1) {
        size_t pairs = std::min(a.size(), b.size());
        std::vector<std::vector<bool>> joined;
        for (size_t i = 0; i < pairs; i++) {
            joined.push_back(a[i]);
            joined.back().insert(joined.back().end(), b[i].begin(), b[i].end());
        }
        std::vector<std::vector<bool>> rest(a.size() > pairs ? a.begin() + long(pairs) : b.begin() + long(pairs), a.size() > pairs ? a.end() : b.end());
        a = joined;
        b = rest;
    }
    std::vector<bool> out;
    for (auto* group : {&a, &b}) for (auto& g : *group) out.insert(out.end(), g.begin(), g.end());
    if (inverted) out.flip();
    return out;
}

inline Pattern euclid(int k, int n, int turn, const Pattern& p) {
    if (n > 256) throw TooMuch();
    std::vector<bool> hits = euclid(k, n);
    std::vector<Step> steps;
    for (int i = 0; i < n; i++) steps.push_back({hits[size_t(modulo(i + turn, n))] ? p : Pattern()});
    return sequence(steps);
}
