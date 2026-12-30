// Plays the parts: asks their patterns what comes next, a little ahead of
// time, and sends it to SuperDirt over OSC with the exact moment to play it.
//
// It has its own thread, so that drawing the screen can never delay a note.

#pragma once

#include "language.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <memory>
#include <mutex>
#include <thread>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

// A note of a synth of our own, for the pictures of its modules.
struct Hit { std::string synth; double start, length, cycle, speed; std::vector<double> keys; };

// A note that is about to play, and where it is in the code.
struct Light {
    std::string part;
    int run, line, from, to;
    double start, end;                         // on the same clock as now()
    std::vector<double> keys;                  // its notes, 60 is middle c
};

// A whole other set of parts, with their synths and where the knobs are.
struct Arrival {
    struct Part { Pattern pattern; int run = 0; bool muted = false; };
    std::map<std::string, Part> parts;
    std::vector<std::shared_ptr<const Patch>> synths;
    std::map<int, double> knobs;
    std::map<std::string, Change> scene;       // what the scene it is in does to its parts
    double tempo = 0;                          // 0: as it is
    Global global;
    std::set<std::string> wet;                 // see Player::effects()
    bool fromStart = false;                    // from its first bar, or on with the count
};

// Another scene: the parts that play in it, and what it does to them.
struct Cue {
    std::map<std::string, Arrival::Part> parts;
    std::map<std::string, Change> changes;
};

class Player {
public:
    static constexpr double AHEAD = 0.12, STEP = 0.03, ORBITS = 12;
    static constexpr double FREEZE = 0.02, THAW = 0.06;      // how long the sound engine gets to pause and go on
    enum State { SILENT, PLAYING, PAUSED, STOPPED };         // stopped: the parts wait to start again

    explicit Player(int port = 57120, int enginePort = 57110) {
        out = socket(AF_INET, SOCK_DGRAM, 0);
        to.sin_family = AF_INET;
        to.sin_port = htons(uint16_t(port));
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        engine = to;
        engine.sin_port = htons(uint16_t(enginePort));
        if (pipe(news) == 0) for (int fd : news) fcntl(fd, F_SETFL, O_NONBLOCK);
        thread = std::thread([this] { loop(); });
    }

    ~Player() {
        { std::lock_guard<std::mutex> hold(lock); quit = true; }
        wake.notify_all();
        thread.join();
    }

    int newsFrom() const { return news[0]; }   // readable when lights() has something new

    void play(const std::string& name, const Pattern& pattern, int run, bool once = false, bool muted = false) {
        std::lock_guard<std::mutex> hold(lock);
        if (halted == STOPPED) { parts.clear(); scene.clear(); }       // the others only come back with start()
        if (halted == PAUSED) goOn();
        if (!playing()) restart();
        Part& p = parts[name];
        p.pattern = pattern;
        p.run = run;
        p.muted = muted;
        p.last = once ? asked.floor() + 1 : INT64_MAX;
        share();
        wake.notify_all();
    }

    // Replaces all parts at once: at the start of a bar when something plays, and
    // right now otherwise. Then they wait for start(). See due().
    void arrive(Arrival a) {
        std::lock_guard<std::mutex> hold(lock);
        const bool live = playing() && halted == PLAYING;
        coming.reset();
        cued.reset();
        toBuild.clear();
        std::map<std::string, std::shared_ptr<const Patch>> next;
        for (auto& p : a.synths) {
            Patch copy = *p;
            auto now = patches.find(p->name);
            copy.spare = now != patches.end() && now->second->spare;
            const std::string same = described(copy);
            auto it = built.find(copy.engineName());
            if (live && it != built.end() && it->second != same) copy.spare = !copy.spare;     // the old one still plays
            auto shared = std::make_shared<const Patch>(copy);
            next[p->name] = shared;
            it = built.find(shared->engineName());
            if (it == built.end() || it->second != described(copy)) toBuild.push_back(shared);
        }
        coming = std::make_unique<Coming>(Coming{std::move(a), std::move(next), 0});
        if (live) {
            const double ready = now() + AHEAD + 0.1 + BUILD * double(toBuild.size());
            coming->at = Frac(asked.floor());
            while (coming->at < asked || timeOf(coming->at) < ready) coming->at = coming->at + 1;
        } else {
            if (halted == PAUSED) { forget(); order("/slop2/stop", 0); }
            halted = STOPPED;
            settleIn();
        }
        wake.notify_all();
    }
    // False when it is too late, or nothing was to come.
    bool cancel() {
        std::lock_guard<std::mutex> hold(lock);
        const bool any = bool(coming);
        coming.reset();
        toBuild.clear();
        return any;
    }
    // When the last arrive() is heard, on the same clock as now().
    double due() const {
        std::lock_guard<std::mutex> hold(lock);
        return !coming ? arrivedAt : halted == PLAYING ? timeOf(coming->at) : 1e18;
    }

    // From the next bar on, only these parts play. The others go on in silence, so
    // that they are at the right place when they come back. A part that is there
    // already stays as it is. From silence or a stop, it starts right away.
    void cue(Cue c) {
        std::lock_guard<std::mutex> hold(lock);
        if (coming) return;
        cued.reset();
        if (halted == STOPPED || !playing()) {
            restart();
            enter(c);
        } else {
            if (halted == PAUSED) goOn();
            const double ready = std::max(now() + AHEAD + 0.01, builtAt + 0.15);      // building takes a moment
            Frac at = Frac(asked.floor());
            while (at < asked || timeOf(at) < ready) at = at + 1;
            cued = std::make_unique<Cued>(Cued{std::move(c), at});
        }
        wake.notify_all();
    }
    void uncue() {
        std::lock_guard<std::mutex> hold(lock);
        cued.reset();
    }
    // When the last cue() is heard.
    double cueDue() const {
        std::lock_guard<std::mutex> hold(lock);
        return !cued ? cuedAt : halted == PLAYING ? timeOf(cued->at) : 1e18;
    }
    // What a scene does to its parts, from now on.
    void sceneChanges(std::map<std::string, Change> all) {
        std::lock_guard<std::mutex> hold(lock);
        scene = std::move(all);
    }

    // Another pattern for a part, also while it waits in a pause or a stop.
    void change(const std::string& name, const Pattern& pattern, int run) {
        std::lock_guard<std::mutex> hold(lock);
        auto it = parts.find(name);
        if (it == parts.end()) return;
        it->second.pattern = pattern;
        it->second.run = run;
    }

    void mute(const std::string& name, bool on) {
        std::lock_guard<std::mutex> hold(lock);
        auto it = parts.find(name);
        if (it != parts.end()) it->second.muted = on;
    }

    // The same for the scene that is on its way.
    void muteCued(const std::map<std::string, bool>& all) {
        std::lock_guard<std::mutex> hold(lock);
        if (cued) for (auto& p : cued->all.parts) { auto it = all.find(p.first); if (it != all.end()) p.second.muted = it->second; }
    }

    // The channel of the sound engine that a part has, or -1.
    int orbit(const std::string& name) const {
        std::lock_guard<std::mutex> hold(lock);
        auto it = parts.find(name);
        return it == parts.end() ? -1 : it->second.orbit;
    }

    // There are twelve sets of effects. These parts use theirs, so the others make
    // room for them when there are more parts than sets.
    void effects(const std::set<std::string>& names) {
        std::lock_guard<std::mutex> hold(lock);
        wet = names;
        share();
    }
    // Parts that are heard and change the effects of each other, because no set was left.
    std::vector<std::vector<std::string>> sharing() const {
        std::lock_guard<std::mutex> hold(lock);
        std::vector<std::vector<std::string>> all;
        for (int o = 0; o < ORBITS; o++) if (clash(o)) all.push_back(heardOn(o));
        return all;
    }

    void drop(const std::string& name) {
        std::lock_guard<std::mutex> hold(lock);
        parts.erase(name);
    }

    State state() const {
        std::lock_guard<std::mutex> hold(lock);
        return parts.empty() ? SILENT : halted;
    }

    // Time stands still. The sound engine forgets the notes it was sent ahead
    // and freezes those that sound, so start() can go on from the same moment.
    void pause() {
        std::lock_guard<std::mutex> hold(lock);
        if (!playing() || halted != PLAYING) return;
        const double t = now();
        frozenAt = std::max(barAt(t + FREEZE), originBar);
        asked = std::min(asked, std::max(barAt(t + 0.004), originBar));
        halted = PAUSED;
        forget();
        order("/slop2/pause", t + FREEZE);
    }

    // Silence at once, and back to the first bar.
    void stop() {
        std::lock_guard<std::mutex> hold(lock);
        halted = STOPPED;
        if (coming) settleIn();                // it is what start() plays then
        if (cued) enter(cued->all);
        cued.reset();
        for (auto it = parts.begin(); it != parts.end();) it = it->second.last != INT64_MAX ? parts.erase(it) : std::next(it);
        originBar = asked = 0;
        holds.clear();
        forget();
        order("/slop2/stop", 0);
    }

    // Goes on after pause() or stop().
    void start() {
        std::lock_guard<std::mutex> hold(lock);
        if (halted == PAUSED) goOn();
        else if (halted == STOPPED && playing()) restart();
        wake.notify_all();
    }

    // Changes what a part plays, or all parts without a name, until release().
    void hold(int key, const Change& change, const std::string& part) {
        std::lock_guard<std::mutex> guard(lock);
        holds[key] = {change, part};
    }
    void release(int key) {
        std::lock_guard<std::mutex> hold(lock);
        holds.erase(key);
    }

    // Where the music is, in bars.
    double bar() const {
        std::lock_guard<std::mutex> hold(lock);
        if (parts.empty() || halted == STOPPED) return 0;
        return halted == PAUSED ? frozenAt.value() : std::max(0.0, originBar.value() + (now() - origin) * speed);
    }

    // Tells the sound engine at once where a knob is, or every knob. This does
    // not wait for the next note.
    void turned(int knob = 0) const {
        std::lock_guard<std::mutex> hold(busLock);
        tell(knobs.of(knob));
        tellGlobal();
    }

    // What is done to everything together, from now on.
    void global(const Global& g) {
        std::lock_guard<std::mutex> hold(busLock);
        together = g;
        tellGlobal();
    }

    // Makes a synth known. The sound engine only builds it when it is new to it.
    void synth(std::shared_ptr<const Patch> patch) {
        std::lock_guard<std::mutex> hold(lock);
        auto now = patches.find(patch->name);
        if (now != patches.end() && now->second->spare != patch->spare) {
            Patch copy = *patch;
            copy.spare = now->second->spare;
            patch = std::make_shared<const Patch>(copy);
        }
        build(*patch);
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
        double bar = playing() && halted == PLAYING ? originBar.value() + (at - origin) * speed : 0;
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
        if (halted == PLAYING) {
            origin = timeOf(asked);
            originBar = asked;
        }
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

    struct Hold { Change change; std::string part; };

    // What arrive() brought, until the bar where it starts.
    struct Coming { Arrival all; std::map<std::string, std::shared_ptr<const Patch>> patches; Frac at; };
    static constexpr double BUILD = 0.06;      // one synth after another, so that notes get through between them
    std::unique_ptr<Coming> coming;
    std::vector<std::shared_ptr<const Patch>> toBuild;
    double arrivedAt = 0, nextBuild = 0;

    struct Cued { Cue all; Frac at; };         // the next scene, until its bar
    std::unique_ptr<Cued> cued;
    double cuedAt = 0;
    std::map<std::string, Change> scene;       // what the one that plays does to its parts

    std::set<std::string> wet;                 // parts with effects that a whole set has

    mutable std::mutex lock, busLock;
    std::condition_variable wake;
    std::map<std::string, Part> parts;
    std::map<int, Hold> holds;                 // by the key that is down
    State halted = PLAYING;                    // PLAYING, PAUSED or STOPPED
    std::vector<Light> fresh;
    using Patches = std::map<std::string, std::shared_ptr<const Patch>>;
    Patches patches;
    std::map<std::string, std::string> built;            // what the sound engine was told to build
    std::vector<Hit> struck;
    double builtAt = 0;
    std::map<std::string, std::string> trouble;
    double origin = 0, speed = 0.5, latest = -1e9;       // speed in bars per second
    Frac originBar, asked, frozenAt;           // asked: how far notes have been sent
    bool quit = false;

    int out = -1, news[2] = {-1, -1};
    sockaddr_in to{}, engine{};
    std::thread thread;

    // What the sound engine needs to build a synth.
    static std::string described(const Patch& patch) {
        std::string types = ",", values, message;
        for (const Atom& a : patch.description()) {
            if (a.word.empty()) { types += "f"; word(values, bits(a.number)); }
            else { types += "s"; text(values, a.word); }
        }
        text(message, "/slop2/synth");
        text(message, types);
        return message + values;
    }
    void build(const Patch& patch) {
        const std::string message = described(patch);
        std::string& is = built[patch.engineName()];
        if (is == message) return;
        is = message;
        builtAt = now();
        sendto(out, message.data(), message.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
    }
    void buildNext() {
        build(*toBuild.front());
        toBuild.erase(toBuild.begin());
        nextBuild = now() + BUILD;
    }

    // The parts that came take over, from the bar up to which notes were sent.
    void settleIn() {
        while (!toBuild.empty()) buildNext();
        origin = timeOf(asked);
        originBar = asked = coming->all.fromStart ? Frac(0) : asked;
        arrivedAt = halted == PLAYING ? origin : now();
        std::map<std::string, Part> next;
        std::set<int> taken;
        for (auto& p : coming->all.parts) {
            Part& mine = next[p.first];
            mine.pattern = p.second.pattern;
            mine.run = p.second.run;
            mine.muted = p.second.muted;
            auto was = parts.find(p.first);
            if (was != parts.end() && taken.insert(was->second.orbit).second) mine.orbit = was->second.orbit;
        }
        // The others get a set where nothing fades out, as long as there is one.
        std::set<int> fading;
        for (auto& p : parts) fading.insert(p.second.orbit);
        parts = std::move(next);
        wet = coming->all.wet;
        share(fading);
        scene = coming->all.scene;
        for (auto& p : coming->patches) patches[p.first] = p.second;
        for (auto& k : coming->all.knobs) knobs.put(k.first, k.second);
        if (coming->all.tempo > 0) speed = coming->all.tempo / 240;
        {
            std::lock_guard<std::mutex> hold(busLock);
            together = coming->all.global;
            tellGlobal();
        }
        holds.clear();
        coming.reset();
    }

    void enter(const Cue& c) {
        for (auto& p : parts) { auto it = c.parts.find(p.first); p.second.muted = it == c.parts.end() || it->second.muted; }
        for (auto& p : c.parts) {
            if (parts.count(p.first)) continue;
            Part& mine = parts[p.first];
            mine.pattern = p.second.pattern;
            mine.run = p.second.run;
            mine.muted = p.second.muted;
        }
        share();
        scene = c.changes;
        cuedAt = timeOf(asked);
    }

    double timeOf(Frac bar) const { return origin + (bar - originBar).value() / speed; }

    Frac barAt(double t) const { return originBar + Frac(std::llround((t - origin) * speed * 46080), 46080); }

    void goOn() {
        origin = now() + THAW;
        originBar = frozenAt;
        halted = PLAYING;
        order("/slop2/go", origin);
        wake.notify_all();
    }

    // Notes that will not play after all have no light.
    void forget() { fresh.clear(); struck.clear(); }

    // Something still sounds, or would when unmuted.
    bool playing() const { return !parts.empty(); }

    // From silence, the first bar starts right away.
    void restart() {
        origin = now() + AHEAD;
        originBar = asked = 0;
        halted = PLAYING;
    }

    // ---- who has which set of effects

    std::vector<std::string> heardOn(int orbit) const {
        std::vector<std::string> all;
        for (auto& p : parts) if (p.second.orbit == orbit && !p.second.muted) all.push_back(p.first);
        return all;
    }
    bool dry(int orbit) const {
        const std::vector<std::string> all = heardOn(orbit);
        return std::none_of(all.begin(), all.end(), [&](const std::string& n) { return wet.count(n); });
    }
    // Every note sets the effects of its set, also a note without any.
    bool clash(int orbit) const { return heardOn(orbit).size() > 1 && !dry(orbit); }

    // A set that nobody has, or else one whose parts are all muted. Or -1.
    int freeOrbit(const std::set<int>& fading) const {
        for (int pass = 0; pass < 2; pass++)
            for (int o = 0; o < ORBITS; o++)
                if ((pass || !fading.count(o)) && std::none_of(parts.begin(), parts.end(), [&](auto& p) { return p.second.orbit == o; })) return o;
        for (int o = 0; o < ORBITS; o++) if (heardOn(o).empty()) return o;
        return -1;
    }
    // Of the sets that nobody uses the effects of, the one with the fewest parts. Or -1.
    int leastDry(int but) const {
        int best = -1;
        for (int o = 0; o < ORBITS; o++) {
            if (o == but || !dry(o)) continue;
            const size_t n = heardOn(o).size();
            if (best < 0 || n < heardOn(best).size()) best = o;
        }
        return best;
    }

    // Everyone gets a set. Those that have one keep it, unless a part with effects
    // has to share: then parts without any move together.
    void share(const std::set<int>& fading = {}) {
        for (auto& p : parts) {
            if (p.second.orbit >= 0) continue;
            int o = freeOrbit(fading);
            if (o < 0) o = leastDry(-1);
            p.second.orbit = o < 0 ? int(parts.size()) % int(ORBITS) : o;
        }
        for (int tries = 0; tries < 64; tries++) {
            bool moved = false;
            for (int o = 0; o < ORBITS && !moved; o++) {
                const std::vector<std::string> here = heardOn(o);
                if (here.size() < 2) continue;
                const int free = freeOrbit(fading);
                const bool bad = clash(o);
                if (free < 0 && !bad) continue;
                // One without effects goes, if there is one
                std::string goes = here.back();
                for (const std::string& n : here) if (!wet.count(n)) goes = n;
                int to = free;
                if (to < 0 && !wet.count(goes)) to = leastDry(o);
                if (to < 0 && wet.count(goes)) {       // two sets without effects become one
                    const int from = leastDry(o), into = from < 0 ? -1 : leastDry(from);
                    if (into >= 0) {
                        for (const std::string& n : heardOn(from)) parts[n].orbit = into;
                        to = from;
                    }
                }
                if (to < 0) continue;
                parts[goes].orbit = to;
                moved = true;
            }
            if (!moved) return;
        }
    }

    void loop() {
        std::unique_lock<std::mutex> hold(lock);
        while (!quit) {
            if (!playing() || halted != PLAYING) { wake.wait(hold); continue; }
            double t = now();
            if (!toBuild.empty() && t >= nextBuild) buildNext();
            if (coming && asked >= coming->at) { settleIn(); if (!playing()) continue; }
            if (cued && asked >= cued->at) { enter(cued->all); cued.reset(); }
            // After a long pause, such as a stopped process, go on from here.
            if (timeOf(asked) < t - 0.5) { origin = t; originBar = asked; }
            Frac until = barAt(t + AHEAD);
            if (coming) until = std::min(until, coming->at);
            if (cued) until = std::min(until, cued->at);
            if (asked < until) {
                Span span{asked, until};
                asked = until;
                std::map<std::string, Part> current = parts;
                Patches known = patches;
                const std::map<int, Hold> held = holds;
                const std::map<std::string, Change> changes = scene;
                std::vector<Hit> hit;
                double start = origin, rate = speed;
                Frac startBar = originBar;
                const unsigned age = orders;
                hold.unlock();                 // the screen never waits for this
                std::vector<Light> lit;
                std::map<std::string, std::string> bad;
                double late = -1e9;
                for (auto& p : current) {
                    if (p.second.muted) continue;
                    try {
                        budget = 5000;
                        Span mine{span.begin, std::min(span.end, Frac(p.second.last == INT64_MAX ? span.end.floor() + 1 : p.second.last))};
                        Events events;
                        Pattern pattern = p.second.pattern;
                        const auto here = changes.find(p.first);
                        if (here != changes.end()) pattern = here->second(pattern);
                        for (auto& h : held) if (h.second.part.empty() || h.second.part == p.first) pattern = h.second.change(pattern);
                        try { events = pattern(mine); }
                        catch (const TooMuch&) {               // what a key or a scene does never takes the part away
                            if (held.empty() && here == changes.end()) throw;
                            budget = 5000;
                            events = p.second.pattern(mine);
                        }
                        // Paused or stopped in the meantime? Then these notes are not to be sent.
                        std::lock_guard<std::mutex> ordered(sending);
                        if (age != orders) break;
                        for (const Event& e : events) {
                            if (!e.starts()) continue;
                            double at = start + (e.span.begin - startBar).value() / rate;
                            double length = (e.span.end - e.span.begin).value() / rate;
                            send(e, at, length, rate, p.second.orbit, known, hit);
                            late = std::max(late, now() - at);
                            for (const Place& place : e.places)
                                lit.push_back({p.first, p.second.run, place.line, place.from, place.to, at, at + std::clamp(length, 0.03, 60.0), notes(e.controls)});
                        }
                    } catch (const std::exception& e) { bad[p.first] = e.what(); }
                }
                hold.lock();
                if (age != orders) continue;
                latest = std::max(latest, late);
                for (auto& b : bad) { trouble[b.first] = b.second; parts.erase(b.first); }
                for (auto it = parts.begin(); it != parts.end();) it = Frac(it->second.last == INT64_MAX ? INT32_MAX : it->second.last) <= span.end ? parts.erase(it) : std::next(it);
                if (struck.size() < 1000) struck.insert(struck.end(), hit.begin(), hit.end());
                if (fresh.size() < 4000) fresh.insert(fresh.end(), lit.begin(), lit.end());
                if (!lit.empty() || !bad.empty()) { ssize_t ignored = write(news[1], "x", 1); (void)ignored; }
            }
            if ((coming && asked >= coming->at) || (cued && asked >= cued->at)) continue;       // the rest of this time is for the new ones
            wake.wait_for(hold, std::chrono::duration<double>(STEP));
        }
    }

    // ---- OSC

    std::mutex sending;                        // a note can't slip out after an order to stop
    std::atomic<unsigned> orders{0};

    // To the sound engine's language side, see bench/synths.scd. Without a
    // time it means right now.
    void order(const std::string& what, double at) {
        std::string message, bundle("#bundle\0", 8);
        text(message, what);
        text(message, ",");
        std::lock_guard<std::mutex> ordered(sending);
        orders++;
        if (at > 0) {
            moment(bundle, at);
            word(bundle, uint32_t(message.size()));
            message = bundle + message;
        }
        sendto(out, message.data(), message.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
    }

    // Sets control buses, right in the audio server.
    void tell(const std::vector<Knobs::Bus>& buses) const {
        if (buses.empty()) return;
        std::string message, types = ",", values;
        for (const Knobs::Bus& b : buses) {
            types += "if";
            word(values, uint32_t(b.number));
            word(values, bits(b.value));
        }
        text(message, "/c_set");
        text(message, types);
        message += values;
        sendto(out, message.data(), message.size(), 0, reinterpret_cast<const sockaddr*>(&engine), sizeof engine);
    }

    Global together;                           // under busLock

    // Its settings, and whether its node runs at all, see bench/transport.scd.
    void tellGlobal() const {
        std::string message, order;
        text(message, "/c_setn");
        text(message, "," + std::string(2 + Global::COUNT, 'f').replace(0, 2, "ii"));
        word(message, uint32_t(Global::FIRST_BUS));
        word(message, uint32_t(Global::COUNT));
        for (const Global::Setting& s : together.all) word(message, bits(s.value()));
        text(order, "/n_run");
        text(order, ",ii");
        word(order, uint32_t(Global::NODE));
        word(order, together.busy());
        for (const std::string& m : {message, order}) sendto(out, m.data(), m.size(), 0, reinterpret_cast<const sockaddr*>(&engine), sizeof engine);
    }

    // SuperDirt wants a moment as seconds since 1900.
    static void moment(std::string& bundle, double at) {
        timespec clock{};
        clock_gettime(CLOCK_REALTIME, &clock);
        double wait = at - now(), seconds = double(clock.tv_sec) + std::floor(wait), rest = double(clock.tv_nsec) / 1e9 + wait - std::floor(wait);
        if (rest >= 1) { rest -= 1; seconds += 1; }
        word(bundle, uint32_t(uint64_t(seconds) + 2208988800u));
        word(bundle, uint32_t(rest * 4294967295.0));
    }

    static void text(std::string& m, const std::string& s) { m += s; m.append(4 - s.size() % 4, '\0'); }
    static void word(std::string& m, uint32_t v) { v = htonl(v); m.append(reinterpret_cast<char*>(&v), 4); }

    static uint32_t bits(double v) {
        float f = float(v);
        uint32_t raw;
        memcpy(&raw, &f, 4);
        return raw;
    }

    // What it plays on the keys. Without a note, a sound is at middle c.
    static std::vector<double> notes(const Controls& controls) {
        std::vector<double> keys;
        if (!pitches(controls, keys) || keys.empty()) keys = {60};
        return keys;
    }

    mutable int leading = 0;

    void send(const Event& e, double at, double length, double rate, int orbit, const Patches& known, std::vector<Hit>& hit) const {
        Controls controls = e.controls;
        // Every note has another number here, and that is what starts the dip, see bench/dynamics.scd
        if (auto lead = controls.find("sidekey"); lead != controls.end()) lead->second = Atom(1 + leading++ % 1000);
        auto sound = controls.find("s");
        auto patch = sound == controls.end() || controls.count("raw") ? known.end() : known.find(sound->second.word);
        if (patch != known.end()) {
            std::vector<double> keys;
            double lowest = pitches(controls, keys) && !keys.empty() ? *std::min_element(keys.begin(), keys.end()) - 60 : 0;
            patch->second->prepare(controls, length, lowest);
            hit.push_back({patch->first, at, controls["held"].number, e.span.begin.value(), rate, notes(e.controls)});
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
        // What SuperDirt hands on as it is, so that it can be a bus that a knob turns.
        static const std::set<std::string> direct = {"cutoff", "resonance", "hcutoff", "hresonance", "bandf", "bandq"};
        for (auto& c : controls) {
            if (ours.count(c.first)) continue;
            const int bus = c.second.live >= 0 && direct.count(c.first) ? knobs.bus(c.second.live) : -1;
            const int volume = c.second.live >= 0 && c.first == "gain" && !controls.count("overgain") ? knobs.bus(c.second.live, Knobs::VOLUME) : -1;
            if (volume >= 0) { types += "ss"; text(values, "amp"); text(values, "c" + std::to_string(volume)); }
            else if (bus >= 0) { types += "ss"; text(values, c.first); text(values, "c" + std::to_string(bus)); }
            else if (c.second.numeric && c.first != "s") number(types, values, c.first, c.second.number);
            else { types += "ss"; text(values, c.first); text(values, c.second.word); }
        }

        {
            std::lock_guard<std::mutex> hold(busLock);
            tell(knobs.fresh());               // before the first note that reads them
        }

        std::vector<double> keys;
        if (!pitches(controls, keys)) keys = {NAN};
        for (double key : keys) {
            std::string itsTypes = types, itsValues = values, message, bundle("#bundle\0", 8);
            if (!std::isnan(key)) number(itsTypes, itsValues, "note", key - 60);
            text(message, "/dirt/play");
            text(message, itsTypes);
            message += itsValues;
            moment(bundle, at);
            word(bundle, uint32_t(message.size()));
            bundle += message;
            sendto(out, bundle.data(), bundle.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
        }
    }
};
