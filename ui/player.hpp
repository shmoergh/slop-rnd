// Plays the parts: asks their patterns what comes next, a little ahead of
// time, and sends it to SuperDirt over OSC with the exact moment to play it.
//
// It has its own thread, so that drawing the screen can never delay a note.

#pragma once

#include "language.hpp"

#include <chrono>
#include <condition_variable>
#include <ctime>
#include <mutex>
#include <thread>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

// A note of a synth of our own, for the pictures of its modules.
struct Hit { std::string synth; double start, length, cycle, speed; };

// A note that is about to play, and where it is in the code.
struct Light {
    std::string part;
    int run, line, from, to;
    double start, end;                         // on the same clock as now()
};

class Player {
public:
    static constexpr double AHEAD = 0.12, STEP = 0.03, ORBITS = 12;

    explicit Player(int port = 57120) {
        out = socket(AF_INET, SOCK_DGRAM, 0);
        to.sin_family = AF_INET;
        to.sin_port = htons(uint16_t(port));
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (pipe(news) == 0) for (int fd : news) fcntl(fd, F_SETFL, O_NONBLOCK);
        thread = std::thread([this] { loop(); });
    }

    ~Player() {
        { std::lock_guard<std::mutex> hold(lock); quit = true; }
        wake.notify_all();
        thread.join();
    }

    int newsFrom() const { return news[0]; }   // readable when lights() has something new

    void play(const std::string& name, const Pattern& pattern, int run, bool once = false) {
        std::lock_guard<std::mutex> hold(lock);
        if (!playing()) restart();
        Part& p = parts[name];
        if (p.orbit < 0) p.orbit = freeOrbit();
        p.pattern = pattern;
        p.run = run;
        p.last = once ? asked.floor() + 1 : INT64_MAX;
        wake.notify_all();
    }

    void mute(const std::string& name, bool on) {
        std::lock_guard<std::mutex> hold(lock);
        auto it = parts.find(name);
        if (it != parts.end()) it->second.muted = on;
    }

    void hush() {
        std::lock_guard<std::mutex> hold(lock);
        parts.clear();
    }

    // Makes a synth known. The sound engine only builds it when it is new to it.
    void synth(std::shared_ptr<const Patch> patch) {
        std::string types = ",", values;
        std::vector<Atom> description = patch->description();
        for (const Atom& a : description) {
            if (a.word.empty()) { types += "f"; word(values, bits(a.number)); }
            else { types += "s"; text(values, a.word); }
        }
        std::string message;
        text(message, "/slop2/synth");
        text(message, types);
        message += values;
        std::lock_guard<std::mutex> hold(lock);
        std::string& known = built[patch->name];
        if (known != message) builtAt = now();
        if (known != message) sendto(out, message.data(), message.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
        known = message;
        patches[patch->name] = std::move(patch);
    }

    // Plays one note of something right now.
    void strike(const std::string& sound, double key, double length, const Controls& more = {}) {
        std::lock_guard<std::mutex> hold(lock);
        Event e;
        e.controls = more;
        e.controls["s"] = Atom(sound);
        e.controls["note"] = Atom(key - 60);
        double at = std::max(now() + 0.03, builtAt + 0.15);      // building takes a moment
        double bar = playing() ? originBar.value() + (at - origin) * speed : 0;
        e.span = {Frac::of(bar), Frac::of(bar) + 1};
        send(e, at, length, speed, int(ORBITS) - 1, patches, struck);
        ssize_t ignored = write(news[1], "x", 1);
        (void)ignored;
    }

    std::vector<Hit> hits() {
        std::lock_guard<std::mutex> hold(lock);
        std::vector<Hit> all;
        all.swap(struck);
        return all;
    }

    // Beats per minute, four beats to a bar.
    void tempo(double bpm) {
        std::lock_guard<std::mutex> hold(lock);
        origin = timeOf(asked);
        originBar = asked;
        speed = bpm / 240;
    }
    double tempo() const {
        std::lock_guard<std::mutex> hold(lock);
        return speed * 240;
    }

    std::vector<Light> lights() {
        char bytes[64];
        while (read(news[0], bytes, sizeof bytes) > 0) {}
        std::lock_guard<std::mutex> hold(lock);
        std::vector<Light> all;
        all.swap(fresh);
        return all;
    }

    // Parts that had to be stopped, and why.
    std::map<std::string, std::string> troubles() {
        std::lock_guard<std::mutex> hold(lock);
        std::map<std::string, std::string> all;
        all.swap(trouble);
        return all;
    }

    // How late the player has ever been with a note, in seconds. Below zero
    // is good: that much time was left.
    double worst() const {
        std::lock_guard<std::mutex> hold(lock);
        return latest;
    }

    static double now() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

private:
    struct Part { Pattern pattern; int run = 0, orbit = -1; bool muted = false; int64_t last = INT64_MAX; };

    mutable std::mutex lock;
    std::condition_variable wake;
    std::map<std::string, Part> parts;
    std::vector<Light> fresh;
    using Patches = std::map<std::string, std::shared_ptr<const Patch>>;
    Patches patches;
    std::map<std::string, std::string> built;            // what the sound engine was told to build
    std::vector<Hit> struck;
    double builtAt = 0;
    std::map<std::string, std::string> trouble;
    double origin = 0, speed = 0.5, latest = -1e9;       // speed in bars per second
    Frac originBar, asked;                     // asked: how far notes have been sent
    bool quit = false;

    int out = -1, news[2] = {-1, -1};
    sockaddr_in to{};
    std::thread thread;

    double timeOf(Frac bar) const { return origin + (bar - originBar).value() / speed; }

    // Something still sounds, or would when unmuted.
    bool playing() const { return !parts.empty(); }

    // From silence, the first bar starts right away.
    void restart() {
        origin = now() + AHEAD;
        originBar = asked = 0;
    }

    int freeOrbit() const {
        for (int o = 0; o < ORBITS; o++) {
            bool taken = false;
            for (auto& p : parts) taken = taken || p.second.orbit == o;
            if (!taken) return o;
        }
        return int(parts.size()) % int(ORBITS);
    }

    void loop() {
        std::unique_lock<std::mutex> hold(lock);
        while (!quit) {
            if (!playing()) { wake.wait(hold); continue; }
            double t = now();
            // After a long pause, such as a stopped process, go on from here.
            if (timeOf(asked) < t - 0.5) { origin = t; originBar = asked; }
            Frac until = originBar + Frac(std::llround((t + AHEAD - origin) * speed * 46080), 46080);
            if (asked < until) {
                Span span{asked, until};
                asked = until;
                std::map<std::string, Part> current = parts;
                Patches known = patches;
                std::vector<Hit> hit;
                double start = origin, rate = speed;
                Frac startBar = originBar;
                hold.unlock();                 // the screen never waits for this
                std::vector<Light> lit;
                std::map<std::string, std::string> bad;
                double late = -1e9;
                for (auto& p : current) {
                    if (p.second.muted) continue;
                    try {
                        budget = 5000;
                        Span mine{span.begin, std::min(span.end, Frac(p.second.last == INT64_MAX ? span.end.floor() + 1 : p.second.last))};
                        for (const Event& e : p.second.pattern(mine)) {
                            if (!e.starts()) continue;
                            double at = start + (e.span.begin - startBar).value() / rate;
                            double length = (e.span.end - e.span.begin).value() / rate;
                            send(e, at, length, rate, p.second.orbit, known, hit);
                            late = std::max(late, now() - at);
                            for (const Place& place : e.places)
                                lit.push_back({p.first, p.second.run, place.line, place.from, place.to, at, at + std::clamp(length, 0.03, 60.0)});
                        }
                    } catch (const std::exception& e) { bad[p.first] = e.what(); }
                }
                hold.lock();
                latest = std::max(latest, late);
                for (auto& b : bad) { trouble[b.first] = b.second; parts.erase(b.first); }
                for (auto it = parts.begin(); it != parts.end();) it = Frac(it->second.last == INT64_MAX ? INT32_MAX : it->second.last) <= span.end ? parts.erase(it) : std::next(it);
                if (struck.size() < 1000) struck.insert(struck.end(), hit.begin(), hit.end());
                if (fresh.size() < 4000) fresh.insert(fresh.end(), lit.begin(), lit.end());
                if (!lit.empty() || !bad.empty()) { ssize_t ignored = write(news[1], "x", 1); (void)ignored; }
            }
            wake.wait_for(hold, std::chrono::duration<double>(STEP));
        }
    }

    // ---- OSC

    static void text(std::string& m, const std::string& s) { m += s; m.append(4 - s.size() % 4, '\0'); }
    static void word(std::string& m, uint32_t v) { v = htonl(v); m.append(reinterpret_cast<char*>(&v), 4); }

    static uint32_t bits(double v) {
        float f = float(v);
        uint32_t raw;
        memcpy(&raw, &f, 4);
        return raw;
    }

    void send(const Event& e, double at, double length, double rate, int orbit, const Patches& known, std::vector<Hit>& hit) const {
        Controls controls = e.controls;
        auto sound = controls.find("s");
        auto patch = sound == controls.end() || controls.count("raw") ? known.end() : known.find(sound->second.word);
        if (patch != known.end()) {
            std::vector<double> keys;
            double lowest = pitches(controls, keys) && !keys.empty() ? *std::min_element(keys.begin(), keys.end()) - 60 : 0;
            patch->second->prepare(controls, length, lowest);
            hit.push_back({patch->first, at, controls["held"].number, e.span.begin.value(), rate});
        }
        std::string types = ",", values;
        auto number = [](std::string& types, std::string& values, const std::string& name, double v) {
            types += "sf";
            text(values, name);
            word(values, bits(v));
        };
        number(types, values, "cps", rate);
        number(types, values, "cycle", e.span.begin.value());
        number(types, values, "delta", length);
        if (!controls.count("orbit")) { types += "si"; text(values, "orbit"); word(values, uint32_t(orbit)); }
        static const std::set<std::string> ours = {"note", "chord", "root", "mode", "add", "octave", "transpose", "raw"};
        for (auto& c : controls) {
            if (ours.count(c.first)) continue;
            if (c.second.numeric && c.first != "s") number(types, values, c.first, c.second.number);
            else { types += "ss"; text(values, c.first); text(values, c.second.word); }
        }

        // SuperDirt wants the moment as seconds since 1900.
        timespec clock{};
        clock_gettime(CLOCK_REALTIME, &clock);
        double wait = at - now(), seconds = double(clock.tv_sec) + std::floor(wait), rest = double(clock.tv_nsec) / 1e9 + wait - std::floor(wait);
        if (rest >= 1) { rest -= 1; seconds += 1; }

        std::vector<double> keys;
        if (!pitches(controls, keys)) keys = {NAN};
        for (double key : keys) {
            std::string itsTypes = types, itsValues = values, message, bundle("#bundle\0", 8);
            if (!std::isnan(key)) number(itsTypes, itsValues, "note", key - 60);
            text(message, "/dirt/play");
            text(message, itsTypes);
            message += itsValues;
            word(bundle, uint32_t(uint64_t(seconds) + 2208988800u));
            word(bundle, uint32_t(rest * 4294967295.0));
            word(bundle, uint32_t(message.size()));
            bundle += message;
            sendto(out, bundle.data(), bundle.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
        }
    }
};
