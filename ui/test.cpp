// Checks the language and its patterns: make test
//
// Expected events are written as "start-end what", with times in bars.

#include "editor.hpp"
#include "keyboard.hpp"
#include "midi.hpp"
#include "patterns.hpp"
#include "player.hpp"
#include "sample.hpp"
#include "shelf.hpp"
#include "stick.hpp"
#include "sockets.hpp"
#include "words.hpp"

#include <cstdio>
#include <sstream>

static int failed = 0, passed = 0;

static std::vector<std::string> split(const std::string& code) {
    std::vector<std::string> lines;
    std::istringstream in(code);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    return lines;
}

static std::string show(double v) {
    char s[32];
    snprintf(s, sizeof s, "%.4g", v);
    return s;
}

// What a part plays in some bars, with the named controls. "pitch" is the key.
static std::string play(const std::string& code, const std::string& what, int from = 0, int to = 1) {
    try {
        Program p = Compiler::compile(split(code));
        budget = 100000;
        Events events = p.pattern({from, to});
        std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.span.begin < b.span.begin; });
        std::string out;
        for (const Event& e : events) {
            if (!e.starts()) continue;
            out += (out.empty() ? "" : " ") + show(e.span.begin.value()) + "-" + show(e.span.end.value());
            std::istringstream names(what);
            for (std::string name; names >> name;) {
                out += ":";
                std::vector<double> keys;
                if (name == "pitch") {
                    pitches(e.controls, keys);
                    for (size_t i = 0; i < keys.size(); i++) out += (i ? "," : "") + show(keys[i]);
                } else if (e.controls.count(name)) {
                    const Atom& a = e.controls.at(name);
                    out += a.word.empty() ? show(a.number) : a.word;
                }
            }
        }
        return out;
    } catch (const Mistake& m) {
        return "line " + std::to_string(m.line + 1) + "." + std::to_string(m.column + 1) + ": " + m.text;
    } catch (const TooMuch& e) { return e.what(); }
}

static void same(const std::string& got, const std::string& wanted, const std::string& about) {
    if (got == wanted) { passed++; return; }
    failed++;
    printf("FAILED %s\n  wanted %s\n  got    %s\n", about.c_str(), wanted.c_str(), got.c_str());
}

static void rhythm(const std::string& value, const std::string& wanted, int from = 0, int to = 1) {
    same(play("a: " + value, "s", from, to), wanted, value);
}
static void part(const std::string& body, const std::string& what, const std::string& wanted, int from = 0, int to = 1) {
    same(play("a\n" + body, what, from, to), wanted, body);
}
static size_t count(const std::string& code, int bars) {
    std::string s = play(code, "", 0, bars);
    return s.empty() ? 0 : size_t(std::count(s.begin(), s.end(), ' ')) + 1;
}
static void between(size_t n, size_t low, size_t high, const char* about) {
    same(n >= low && n <= high ? "ok" : std::to_string(n), "ok", about);
}

// Plays into a socket for a moment and looks at what arrives.
static void testPlayer() {
    int in = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof at;
    bind(in, reinterpret_cast<sockaddr*>(&at), size);
    getsockname(in, reinterpret_cast<sockaddr*>(&at), &size);
    timeval patience{0, 300000};
    setsockopt(in, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof patience);

    Player player(ntohs(at.sin_port));
    player.tempo(240);                         // a bar lasts a second
    player.play("a", Compiler::compile({"a: 909*10", "  chords am"}).pattern, 7);
    std::vector<double> times;
    std::string first;
    uint8_t p[1024];
    for (double end = Player::now() + 1.05; Player::now() < end;) {
        ssize_t n = recv(in, p, sizeof p, 0);
        if (n < 20) continue;
        auto word = [&](size_t i) { uint32_t v; memcpy(&v, p + i, 4); return ntohl(v); };
        times.push_back(double(word(8)) - 2208988800.0 + word(12) / 4294967296.0);
        if (first.empty()) first.assign(reinterpret_cast<char*>(p) + 20, size_t(n) - 20);
        same(std::to_string(word(16)), std::to_string(n - 20), "size in the bundle");
    }
    std::vector<Light> lights = player.lights();
    player.stop();
    double worst = 0;                          // three notes at each of the moments
    for (size_t i = 0; i < times.size(); i++) worst = std::max(worst, std::fabs(times[i] - times[0] - double(i / 3) * 0.1));
    between(times.size(), 30, 36, "notes in a second");
    same(worst < 0.0005 ? "ok" : std::to_string(worst), "ok", "even timing");
    same(first.compare(0, 12, std::string("/dirt/play\0\0", 12)) == 0 ? "ok" : "no", "ok", "address");
    same(first.find(std::string("s\0\0\0" "909\0", 8)) != std::string::npos ? "ok" : "no", "ok", "909 is sent as a name");
    same(first.find("note") != std::string::npos ? "ok" : "no", "ok", "note is sent");
    same(lights.empty() ? "none" : lights[0].part + std::to_string(lights[0].run) + ":" + std::to_string(lights[0].from) + "-" + std::to_string(lights[0].to), "a7:3-6", "light");
    same(player.worst() < -0.05 ? "ok" : std::to_string(player.worst()), "ok", "sent ahead of time");
    close(in);
}

// A sound engine that keeps the notes it is sent, and forgets those to come
// when it is told to pause, like the real one.
static std::string joined(const std::vector<std::string>& lines);

static void testEditor() {
    // Types into an editor. "|" is the cursor in what comes out, "_" the other end of a selection.
    auto type = [](const std::string& start, const std::string& keys) {
        Editor e;
        e.lines.clear();
        for (auto& l : split(start)) e.lines.push_back(decode(l));
        if (e.lines.empty()) e.lines.push_back(U"");
        e.line = int(e.lines.size()) - 1;
        e.end();
        for (char c : keys) switch (c) {
            case 'L': e.move(0, -1); break;
            case 'R': e.move(0, 1); break;
            case 'U': e.move(-1, 0); break;
            case 'S': e.move(0, -1, true); break;
            case 'W': e.move(-1, 0, true); break;
            case 'B': e.backspace(); break;
            case 'D': e.forwardDelete(); break;
            case 'Z': e.undo(); break;
            case 'Y': e.redo(); break;
            case 'C': e.copy(); break;
            case 'X': e.cut(); break;
            case 'V': e.paste(); break;
            case 'A': e.selectAll(); break;
            case '\n': e.newline(); break;
            default: e.insert(char32_t(c));
        }
        if (e.selected()) e.lines[size_t(e.anchor.line)].insert(size_t(e.anchor.col), 1, U'_');
        e.lines[size_t(e.line)].insert(size_t(e.col + (e.selected() && e.anchor.line == e.line && e.anchor.col < e.col)), 1, U'|');
        std::string s;
        for (auto& l : e.lines) s += (s.empty() ? "" : "/") + encode(l);
        return s;
    };
    same(type("a: ", "[bd <a"), "a: [bd <a|>]", "brackets come in pairs");
    same(type("a: ", "[bd <a b>]*2"), "a: [bd <a b>]*2|", "typing the closing ones too");
    same(type("a: bd", "LL("), "a: (|bd", "no pair right before a word");
    same(type("a: [[bd]", "L]"), "a: [[bd]|]", "a missing bracket is typed");
    same(type("a: ", "[(BB"), "a: |", "an empty pair goes at once");
    same(type("a: bd cp", "SSSSS["), "a: [_bd cp|]", "brackets around a selection");
    same(type("a: bd cp", "SSx"), "a: bd x|", "typing over a selection");
    same(type("a: bd", "SSCRRV"), "a: bdbd|", "copy and paste");
    same(type("a: bd\nb: cp", "UXV"), "a: bd/b: cp|", "cut and paste a line");
    same(type("a: bd\nb: cp", "WC\n"), "a: bd/  |", "a selection over two lines");
    same(type("a: bd", " cpZ"), "a: bd|", "undo");
    same(type("a: bd", " cpZY"), "a: bd cp|", "redo");
    same(type("a: bd", " cpZxY"), "a: bdx|", "nothing to redo after typing");
    same(type("a: bd # it", " (hi"), "a: bd # it (hi|", "no pairs in a comment");
    same(type("a", "\nnote 0\n\nb"), "a/  note 0//b|", "lines of a part");
    same(type("key 5 hold", "\n"), "key 5 hold/  |", "a line under a key");
    same(type("a: bd", "LLDD"), "a: |", "delete");
    same(type("a: bd\nb: cp", "ABx"), "x|", "all of it");
}

static void testKeyboard() {
    // "+29" is Ctrl down, "-29" up, a plain number both.
    auto type = [](const std::string& layout, const std::string& codes) {
        KeyReader r;
        r.layout = layout;
        std::istringstream in(codes);
        Text out;
        for (std::string c; in >> c;) {
            KeyPress k = r.read(atoi(c.c_str() + (c[0] == '+' || c[0] == '-')), c[0] != '-');
            if (k.ctrl && k.base) (out += U'^') += k.base;
            else if (k.down && k.sign) out += k.sign;
            if (c[0] != '+' && c[0] != '-') r.read(atoi(c.c_str()), 0);
        }
        return encode(out);
    };
    Clicks clicks;
    std::string far;
    for (double at : {1.0, 2.0, 2.06, 2.08}) far += show(clicks.read(at, at < 2.07, false)) + " ";
    same(far + show(clicks.read(2.09, true, true)), "0.0125 0.0125 0.025 -0.04 0.0025", "clicks of a volume knob");
    for (auto& l : layouts())
        for (const Text& t : {l.second.base, l.second.shift, l.second.alt}) same(std::to_string(t.size()), "48", "keys of " + l.first);
    same(type("us", "30 +42 30 9 10 -42 26 27 43 12"), "aA*([]\\-", "us");
    same(type("de", "21 44 +100 9 10 86 16 -100 +42 27 -42"), "zy[]|@*", "de");
    same(type("hu", "41 21 +100 33 34 48 49 51 53 45 -100 +42 7 8 -42 39 40"), "0z[]{};*#/=éá", "hu");
    same(type("uk", "43 +42 43 4 -42"), "#~£", "uk");
    same(type("us", "58 30 2 +42 30 -42 58 30"), "A1aa", "caps lock");
    same(type("de", "+29 21 -29 44"), "^zy", "ctrl goes by the sign on the key");
    same(type("us", "+42 +54 -42 30 -54 30"), "Aa", "two shifts");

    MidiReader m;
    std::string turned;
    for (int b : {0xB0, 21, 127, 0xF8, 22, 0xFE, 0, 0x90, 60, 100, 0xB2, 64, 127, 7, 64, 0xF0, 1, 2, 0xF7, 21, 5})
        if (m.read(uint8_t(b))) turned += std::to_string(m.control) + ":" + show(m.place) + " ";
    same(turned, "21:1 22:0 263:0.5039 ", "midi");
}

struct Engine {
    struct Note { double at, bar; std::string all; };
    std::vector<Note> notes;
    std::vector<std::pair<double, std::string>> orders;
    std::map<uint32_t, float> buses;
    double busAt = 0;
    int in = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at{};

    Engine() {
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof at;
        bind(in, reinterpret_cast<sockaddr*>(&at), size);
        getsockname(in, reinterpret_cast<sockaddr*>(&at), &size);
        timeval patience{0, 5000};
        setsockopt(in, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof patience);
    }
    ~Engine() { close(in); }
    int port() const { return ntohs(at.sin_port); }

    static double clock() {
        using namespace std::chrono;
        return duration<double>(system_clock::now().time_since_epoch()).count();
    }

    void listen(double seconds) {
        static char p[65536];
        for (double end = Player::now() + seconds; Player::now() < end;) {
            ssize_t n = recv(in, p, sizeof p, 0);
            if (n <= 0) continue;
            auto word = [&](const char* from) { uint32_t v; memcpy(&v, from, 4); return ntohl(v); };
            std::string m(p, size_t(n));
            double when = clock();
            if (m[0] == '#') { when = double(word(p + 8)) - 2208988800.0 + word(p + 12) / 4294967296.0; m = m.substr(20); }
            const std::string address = m.c_str();
            if (address == "/dirt/play") {
                size_t c = m.find(std::string("cycle\0\0\0", 8));
                uint32_t raw = word(m.data() + c + 8);
                float bar;
                memcpy(&bar, &raw, 4);
                notes.push_back({when, bar, m});
            } else if (address == "/c_set") {
                busAt = Player::now();
                size_t types = 8, from = types + (strlen(m.c_str() + types) + 4) / 4 * 4;
                for (; from + 8 <= m.size(); from += 8) {
                    uint32_t raw = word(m.data() + from + 4);
                    memcpy(&buses[word(m.data() + from)], &raw, 4);
                }
            } else {
                orders.push_back({when, address});
                const double t = clock();
                if (address == "/slop2/pause" || address == "/slop2/stop") notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& x) { return x.at > t; }), notes.end());
            }
        }
    }
};

static void testPause() {
    Engine engine;
    Player player(engine.port(), engine.port());
    player.tempo(240);
    player.play("a", Compiler::compile({"a: hh*10"}).pattern, 1);
    engine.listen(0.67);
    player.pause();
    engine.listen(0.25);
    const size_t before = engine.notes.size();
    const double bar = player.bar();
    same(std::to_string(player.state()), std::to_string(Player::PAUSED), "paused");
    same(show(std::fabs(bar - 0.57) < 0.03), "1", "paused where it was");
    engine.listen(0.2);
    same(std::to_string(engine.notes.size() - before), "0", "nothing is sent in a pause");
    same(show(player.bar()), show(bar), "time stands still");
    player.start();
    engine.listen(0.6);
    std::vector<Engine::Note>& n = engine.notes;
    std::string bars;
    double off = 0;
    for (size_t i = 0; i < n.size(); i++) {
        if (std::fabs(n[i].bar - double(i) * 0.1) > 1e-4) bars += " " + show(n[i].bar);
        if (i && i != before) off = std::max(off, std::fabs(n[i].at - n[i - 1].at - 0.1));
    }
    between(n.size(), 11, 14, "notes around a pause");
    same(bars, "", "every note plays once");
    same(off < 0.0005 ? "ok" : show(off), "ok", "even timing after a pause");
    same(engine.orders.size() == 2 ? engine.orders[0].second + engine.orders[1].second : "", "/slop2/pause/slop2/go", "orders");
    const double gone = engine.orders[1].first - engine.orders[0].first;
    same(std::fabs(n[before].at - n[before - 1].at - 0.1 - gone) < 0.001 ? "ok" : show(n[before].at - n[before - 1].at - 0.1 - gone), "ok", "goes on from the same moment");

    player.stop();
    engine.listen(0.15);
    n.clear();
    same(show(player.bar()) + std::to_string(player.state()), "0" + std::to_string(Player::STOPPED), "stopped at the start");
    player.start();
    engine.listen(0.12);
    same(n.empty() ? "none" : show(n[0].bar), "0", "starts from the first bar");
    player.stop();
    n.clear();
    player.play("b", Compiler::compile({"b: cp*4"}).pattern, 2);
    engine.listen(0.3);
    bool others = false;
    for (auto& x : n) others = others || x.all.find("hh") != std::string::npos;
    same(others ? "yes" : "no", "no", "after a stop only what is run plays");

    // What a key holds
    auto held = Compiler::compile({"key 5 hold b", "  hurry 4"}).key;
    player.hold(5, held->hold, held->part);
    engine.listen(0.2);
    n.clear();
    engine.listen(0.5);
    between(n.size(), 7, 9, "notes while a key is held");
    player.release(5);
    engine.listen(0.2);
    n.clear();
    engine.listen(0.5);
    between(n.size(), 1, 3, "notes after that");
}

static Arrival::Part arriving(const std::string& code, int run, bool muted = false) {
    return {Compiler::compile(split(code)).pattern, run, muted};
}

// Everything else at the start of a bar.
static void testArrival() {
    Engine engine;
    Player player(engine.port(), engine.port());
    auto sounds = [&](const std::string& s) {
        std::vector<Engine::Note> all;
        for (auto& n : engine.notes) if (n.all.find(std::string("s\0\0\0", 4) + s) != std::string::npos) all.push_back(n);
        return all;
    };
    auto synth = [](const std::string& code) { return std::make_shared<const Patch>(Patch::read(split(code))); };
    player.tempo(240);
    player.synth(synth("synth s\n  saw\n  out\n"));
    player.play("a", Compiler::compile({"a: hh*10"}).pattern, 1);
    player.play("b", Compiler::compile({"b: s*10"}).pattern, 2);
    engine.listen(0.3);
    Arrival next;
    next.parts["a"] = arriving("a: cp*5", 3);
    next.parts["b"] = arriving("b: s*5", 4);
    next.parts["c"] = arriving("c: oh*5", 5, true);
    next.synths = {synth("synth s\n  pulse\n  out\n")};
    next.knobs[7] = 0.25;
    next.tempo = 120;
    knobs.put(7, 0);
    const int orbit = player.orbit("a");
    player.arrive(next);
    const double due = player.due();
    same(show(knobs.at(7)), "0", "the knobs wait for the bar");
    engine.listen(due - Player::now() + 0.9);
    auto before = sounds("hh"), after = sounds("cp");
    between(before.size(), 10, 10, "the old part plays up to the bar");
    same(after.empty() ? "none" : show(after[0].bar), "1", "the new one starts at the bar");
    const double wall = Engine::clock() - Player::now();
    same(!after.empty() && std::fabs(after[0].at - wall - due) < 0.001 ? "ok" : "no", "ok", "when it said");
    same(!after.empty() && !before.empty() && std::fabs(after[0].at - before.back().at - 0.1) < 0.001 ? "ok" : "no", "ok", "without a gap");
    same(after.size() > 1 && std::fabs(after[1].at - after[0].at - 0.4) < 0.001 ? "ok" : "no", "ok", "in its own tempo");
    between(sounds("z_s").size(), 9, 10, "the old synth plays up to the bar");
    same(sounds("y_s").empty() ? "none" : show(sounds("y_s")[0].bar), "1", "the new one has a name of its own");
    same(sounds("oh").empty() ? "ok" : "no", "ok", "a muted part is silent");
    same(show(knobs.at(7)), "0.25", "the knobs moved");
    same(std::to_string(player.orbit("a")), std::to_string(orbit), "a part keeps its channel");
    player.mute("c", false);
    engine.listen(0.6);
    same(sounds("oh").empty() ? "no" : "ok", "ok", "until it is unmuted");

    // Taken back, then stopped while it waits
    Arrival third;
    third.parts["d"] = arriving("d: sn*4", 6);
    third.fromStart = true;
    player.arrive(third);
    same(player.cancel() ? "yes" : "no", "yes", "it can be taken back");
    same(player.cancel() ? "yes" : "no", "no", "but only once");
    engine.listen(0.1);
    player.arrive(third);
    player.stop();
    engine.listen(0.1);
    engine.notes.clear();
    player.start();
    engine.listen(0.4);
    same(sounds("sn").empty() ? "none" : show(sounds("sn")[0].bar), "0", "stop brings it at once, play starts it");
    same(engine.notes.size() == sounds("sn").size() ? "ok" : "no", "ok", "and nothing else");

    // In a pause
    player.pause();
    Arrival fourth;
    fourth.parts["e"] = arriving("e: hh*4", 7);
    player.arrive(fourth);
    same(std::to_string(player.state()), std::to_string(Player::STOPPED), "in a pause it is there at once and waits");
    engine.listen(0.2);
    engine.notes.clear();
    player.start();
    engine.listen(0.3);
    same(!engine.notes.empty() && engine.notes.size() == sounds("hh").size() ? "ok" : "no", "ok", "play starts it");
    engine.listen(0.3);
    Arrival fifth;                                              // from its first bar, while the count is at 1 or more
    fifth.parts["f"] = arriving("f: <cp oh>", 8);
    fifth.fromStart = true;
    fifth.tempo = 240;
    engine.notes.clear();
    player.arrive(fifth);
    engine.listen(player.due() - Player::now() + 1.2);
    same(sounds("cp").empty() ? "none" : show(sounds("cp")[0].bar), "0", "a piece starts from its first bar");
    same(sounds("oh").empty() ? "none" : show(sounds("oh")[0].bar), "1", "and goes on");
}

// More parts than sets of effects.
static void testSharing() {
    Engine engine;
    Player player(engine.port(), engine.port());
    auto name = [](int i) { return "p" + std::to_string(i); };
    auto play = [&](int i) { player.play(name(i), Compiler::compile({name(i) + ": hh"}).pattern, i); };
    auto orbits = [&](int n) { std::set<int> all; for (int i = 0; i < n; i++) all.insert(player.orbit(name(i))); return std::to_string(all.size()); };
    auto shared = [&] { std::string s; for (auto& g : player.sharing()) s += listed(g) + ";"; return s; };
    player.effects({"p0", "p1", "p13"});
    for (int i = 0; i < 12; i++) play(i);
    same(orbits(12), "12", "twelve parts have a set each");
    const int first = player.orbit("p0"), second = player.orbit("p1");
    play(12);
    same(orbits(13) + shared(), "12", "the next one goes to one without effects");
    play(13);
    same(shared(), "", "one with effects gets a set of its own");
    same(std::to_string(player.orbit("p0")) + std::to_string(player.orbit("p1")), std::to_string(first) + std::to_string(second), "and the others with effects stay where they are");
    player.effects({"p0", "p1", "p13", "p12"});
    same(shared(), "", "also when it gets effects later");
    std::set<std::string> all;
    for (int i = 0; i < 14; i++) all.insert(name(i));
    player.effects(all);
    same(std::to_string(player.sharing().size()), "2", "too many with effects have to share");
    player.mute("p3", true);
    player.mute("p4", true);
    player.effects(all);
    same(shared(), "", "but not with parts that are silent");
    player.mute("p3", false);
    player.mute("p4", false);
    for (int i = 0; i < 2; i++) player.drop(name(i));
    player.effects(all);
    same(shared(), "", "a set that is free again is used");
    // All at once
    Arrival a;
    for (int i = 0; i < 16; i++) a.parts["q" + std::string(1, char('a' + i))] = arriving("q: hh", i);
    a.wet = {"qa", "qb", "qc", "qd", "qe", "qf", "qg", "qh", "qi", "qj", "qp"};
    player.stop();
    player.arrive(a);
    same(shared(), "", "five without effects share one set");
    same(listed({"a"}) + "/" + listed({"a", "b"}) + "/" + listed({"a", "b", "c"}), "a/a and b/a, b and c", "a list in words");
    const auto what = [](const char* t) { std::string s; for (auto& e : sharedEffects(decode(t))) s += e + ";"; return s; };
    same(what("room: bd*4\n  gain 1 # delay\n  sometimes: size .5\n  compress .4\n"), "compress;room;", "which effects a part uses");
}

// Removing, and a copy that goes away and comes back.
static void testStick() {
    char folder[] = "/tmp/slop2-stick-XXXXXX";
    if (!mkdtemp(folder)) return;
    const std::string top = folder, here = top + "/here", copy = top + "/copy one";
    mkdir(here.c_str(), 0755);
    Shelf s{here};
    auto all = [](const std::string& of) {
        std::vector<std::string> names;
        for (auto& e : files::recursive_directory_iterator(of)) if (e.is_regular_file()) names.push_back(e.path().string().substr(of.size() + 1));
        std::sort(names.begin(), names.end());
        std::string list;
        for (auto& n : names) list += n + ";";
        return list;
    };
    auto came = [&](const Came& c) { return std::to_string(c.pieces) + " " + std::to_string(c.takes) + " " + std::to_string(c.ideas) + (c.failed ? " failed" : ""); };
    writeWhole(s.path("moon"), "a: bd\n");
    writeWhole(s.path("deck"), "a: hh\n");
    s.keep("moon", "a: bd*2\n", {{"a", false}});
    s.opened("moon");
    mkdir((here + "/library").c_str(), 0755);
    mkdir((here + "/library/beats").c_str(), 0755);
    writeWhole(here + "/library/beats/mine.slop", "x: x*4\n");
    same(std::to_string(copyAll(here, copy)), "4", "how many are copied");
    same(all(copy), "deck.slop;library/beats/mine.slop;moon.slop;takes/moon/1.slop;", "what is copied");
    same(came(bringAll(copy, here)), "0 0 0", "nothing is new");

    writeWhole(s.path("moon"), "a: bd*3\n");
    same(came(bringAll(copy, here)) + " " + Shelf::read(s.path("moon")), "0 1 0 a: bd*3\n", "a changed piece stays, the other one is a take");
    same(came(bringAll(copy, here)), "0 0 0", "but only once");
    const Shelf::Moves gone = s.remove("moon", 0);
    same(all(here), ".open;deck.slop;library/beats/mine.slop;removed/moon.slop;removed/takes/moon/1.slop;removed/takes/moon/2.slop;", "removed with its takes");
    same(Shelf::putBack(gone) ? all(here) : "", ".open;deck.slop;library/beats/mine.slop;moon.slop;takes/moon/1.slop;takes/moon/2.slop;", "and back");
    s.remove("moon", 1);
    writeWhole(s.path("moon", 1), "b\n");
    s.remove("moon", 1);
    same(all(here + "/removed"), "takes/moon/1 2.slop;takes/moon/1.slop;", "two of one name");
    s.remove("moon", 0);
    s.remove("deck", 0);
    same(came(bringAll(copy, here)), "2 1 0", "what was removed comes from the copy");
    const Shelf::Moves deck = s.remove("deck", 0);
    writeWhole(s.path("deck"), "new\n");
    same(std::string(Shelf::putBack(deck) ? "yes" : "no") + " " + Shelf::read(s.path("deck")), "no new\n", "never over another one");
    files::remove_all(top);
}

static void testShelf() {
    char folder[] = "/tmp/slop2-shelf-XXXXXX";
    if (!mkdtemp(folder)) return;
    Shelf s;
    s.folder = folder;
    auto names = [&] { std::string all; for (auto& p : s.pieces()) all += p.name + ";"; return all; };
    writeWhole(s.path("night shift"), "tempo 124\n");
    writeWhole(s.folder + "/session.before-squares.slop", "a: bd\n");
    writeWhole(s.folder + "/notes.txt", "x");
    same(names(), "night shift;", "only pieces are listed");
    same(std::to_string(s.keep("night shift", "a: bd\nb: hh\n", {{"a", false}, {"b", true}})), "1", "the first take");
    same(std::to_string(s.keep("night shift", "a: bd\nb: hh\n", {{"a", false}, {"b", true}})), "1", "the same again is no new take");
    same(std::to_string(s.keep("night shift", "a: bd\nb: hh\n", {{"a", false}, {"b", false}})), "2", "unmuted it is");
    Playing playing;
    same(Shelf::read(s.path("night shift", 1)), "# playing a, muted b\na: bd\nb: hh\n", "how a take is written");
    same(Shelf::open(Shelf::read(s.path("night shift", 1)), playing), "a: bd\nb: hh\n", "its code");
    same(std::to_string(playing.size()) + (playing["a"] ? "m" : "p") + (playing["b"] ? "m" : "p"), "2pm", "which parts played");
    same(Shelf::open(Shelf::closed("x: cp\n", {{"x", true}}), playing) + (playing["x"] ? "m" : "p"), "x: cp\nm", "only muted parts");
    Shelf::open(Shelf::closed("x: cp\n", {}), playing);
    same(std::to_string(playing.size()), "0", "nothing played");
    std::string scene;
    Shelf::open(Shelf::closed("x: cp\n", {{"x", false}, {"y", true}}, "drop"), playing, &scene);
    same(scene + std::to_string(playing.size()) + (playing["x"] ? "m" : "p") + (playing["y"] ? "m" : "p"), "drop2pm", "the scene of a take");
    Shelf::open(Shelf::closed("x: cp\n", {{"x", false}}, "drop"), playing, &scene);
    same(scene + std::to_string(playing.size()), "drop1", "with nothing muted");
    Shelf::open(Shelf::closed("x: cp\n", {{"x", false}}), playing, &scene);
    same(scene, "", "no scene");
    same(Shelf::open("# my song\nx: cp\n", playing), "# my song\nx: cp\n", "a comment stays");
    same(Shelf::open("", playing) + Shelf::open("# playing a", playing), "", "short files");
    writeWhole(s.path("b"), "");
    same(s.rename("night shift", "b") ? "yes" : "no", "no", "a name that is taken");
    same(s.rename("night shift", "../x") ? "yes" : "no", "no", "a name that is a path");
    same(s.rename("night shift", "day") ? "yes" : "no", "yes", "another name");
    same(std::to_string(s.takes("day").size()) + std::to_string(s.takes("night shift").size()), "20", "the takes come along");
    same(std::to_string(s.takes("day")[1].playing.size()), "2", "parts of a take");
    s.opened("day");
    same(s.opened(), "day", "which one is open");
    s.opened("gone");
    same(s.opened(), "", "unless it is gone");
    const std::string fresh = s.freshName();
    same(Shelf::named(fresh) ? "ok" : fresh, "ok", "a made-up name");
    for (const char* f : {"takes/day/1.slop", "takes/day/2.slop", "takes/day", "takes", "day.slop", "b.slop", "session.before-squares.slop", "notes.txt", ".open", ""}) remove((s.folder + "/" + f).c_str());
    same(Shelf::there(s.folder) ? "left" : "gone", "gone", "nothing else was written");
}

// What pulling a knob onto a line makes of it.
static void testSockets() {
    auto plug = [](std::vector<std::string> block, size_t n) {
        Socket s;
        int taken = 0;
        if (!findSocket(block, n, s, &taken)) return taken ? "taken by " + std::to_string(taken) : std::string("no");
        const size_t before = block.size();
        block = plugged(block, s, 2);
        try { Compiler::compile(block); } catch (const Mistake& m) { return "mistake: " + m.text; }
        return block[n + block.size() - before];
    };
    auto inPart = [&](const std::string& l) { return plug({"a: bd*4", l}, 1); };
    same(inPart("  gain .8"), "  gain knob 2 0 to 1.5 at .8", "a knob on gain");
    same(inPart("  room .2 # big"), "  room knob 2 at .2 # big", "a knob from 0 to 1, with a comment");
    same(inPart("  lpf 30"), "  lpf knob 2 30 to 10000 at 30", "a value outside the usual ends");
    same(inPart("  hurry 2"), "  hurry knob 2 .25 to 4 at 2", "a knob on a change");
    same(inPart("  gain * .5"), "  gain * knob 2 0 to 2 at .5", "a knob on a factor");
    same(inPart("  gain [1 .5]*4 # x"), "  gain * knob 2 0 to 2 at 1", "a pattern gets a line below it");
    same(inPart("  lpf sine 200 to 900"), "  lpf * knob 2 .25 to 4 at 1", "a movement too");
    same(inPart("  room knob 1"), "taken by 1", "a taken setting");
    for (const char* l : {"  slice 4 0 2", "  cut 1", "  vowel a", "  reverse", "  notes 0 2", "  gain", ""}) same(inPart(l), "no", std::string("no knob on") + l);
    same(plug({"a: bd"}, 0), "no", "not on the name");
    same(plug({"key 5 hold", "  hurry 2"}, 1), "no", "not in a key");
    same(plug({"scene a", "  gain", "    lpf 400"}, 2), "    lpf knob 2 50 to 10000 at 400", "in a scene");
    same(plug({"scene a", "  gain", "    lpf 400"}, 1), "no", "but not on a part in it");
    const std::vector<std::string> synth = {"synth x", "  saw", "  lpf 700 follow env .4 # low", "    res .2", "    slope soft", "  env", "    decay .3", "  out .8"};
    const char* const with[] = {"  saw knob 2 at .8", "  lpf knob 2 30 to 16000 at 700 follow env .4 # low", "    res knob 2 at .2", "no", "no", "    decay knob 2 .005 to 4 at .3", "  out knob 2 at .8"};
    for (size_t i = 1; i < synth.size(); i++) same(plug(synth, i), with[i - 1], "a knob on" + synth[i]);
    auto pulled = [](const std::string& l, double v) { KnobText k; findKnob(l, k); return unplugged(l, k, v); };
    same(pulled("  lpf knob 1 200 to 4000 at 900 follow env .4 # a", 900), "  lpf 900 follow env .4 # a", "a knob taken off");
    same(pulled("  lpf knob 1 200 to 4000 steps 8", 300), "  lpf 300", "with its steps");
}

static void testKnobs() {
    auto about = [](const std::string& line) {
        KnobText k;
        if (!findKnob(line, k)) return std::string("none");
        if (!k.wrong.empty()) return std::to_string(k.wrongAt) + ": " + k.wrong;
        return std::to_string(k.knob) + (k.ranged ? " " + show(k.range.low) + "-" + show(k.range.high) : "") + (k.placed ? " " + show(k.at) : "") + " " + std::to_string(k.from) + "," + std::to_string(k.to);
    };
    same(about("  lpf knob 1 200 to 4000 at 900"), "1 200-4000 900 24,31", "a knob");
    same(about("  room knob 2"), "2 13,13", "a knob from 0 to 1");
    same(about("  lpf knob 1 200 to 4000 follow env .5"), "1 200-4000 24,24", "a knob in a module");
    same(about("  lpf 200"), "none", "no knob");
    same(about("knob"), "none", "a part called knob");
    same(about("  lpf knob 9"), "11: there are knobs 1 to 8, like: knob 1 200 to 4000", "knob 9");
    same(about("  lpf knob 1 200"), "13: a knob needs two ends, like: knob 1 200 to 4000", "a knob with one end");
    same(show(Range{200, 4000}.value(0.5)) + " " + show(Range{0, 10}.value(0.5)) + " " + show(Range{4000, 200}.place(4000)), "894.4 5 0", "where a knob gets to");

    knobs.put(1, 0.5);
    same(play("a: bd\n  lpf knob 1 200 to 4000", "cutoff"), "0-1:894.4", "a knob in a part");
    same(play("a: bd\n  room knob 1", "room"), "0-1:0.5", "a knob without ends");
    same(play("a: bd*2\n  gain knob 1\n  gain * .5", "gain"), "0-0.5:0.25 0.5-1:0.25", "a knob times something");
    same(play("a: bd\n  lpf knob 1", ""), "line 2.7: say how far, like: lpf knob 1 200 to 4000", "a filter needs ends");
    same(play("a: bd\n  lpf knob 1 200 too 4000", ""), "line 2.14: a knob needs two ends, like: knob 1 200 to 4000", "too");

    const std::string synth = "synth hauler\n  saw .8\n  lpf knob 1 200 to 4000 at 894 follow env .4\n    res knob 2 at .3\n  env\n  out .8\n";
    Patch p = Patch::read(split(synth));
    same(joined(p.write()), synth, "a synth with knobs is written as it was read");
    Controls c;
    p.prepare(c, 1, 0);
    same(c[p.argument(*p.find("lpf"), 0)].word.substr(0, 3), "c16", "a module gets a bus");

    // From turning it until the audio server is told
    Engine engine;
    Player player(engine.port(), engine.port());
    player.tempo(240);
    player.play("a", Compiler::compile({"a: hh*8", "  lpf knob 3 200 to 4000", "  room knob 3", "  gain knob 3"}).pattern, 1);
    engine.listen(0.2);
    size_t at = engine.notes.empty() ? std::string::npos : engine.notes[0].all.find(std::string("cutoff\0\0c16", 11));
    same(at == std::string::npos ? "no" : "yes", "yes", "a filter gets a bus");
    same(engine.notes.empty() || engine.notes[0].all.find(std::string("amp\0c16", 7)) == std::string::npos ? "no" : "yes", "yes", "so does the volume");
    const uint32_t bus = at == std::string::npos ? 0 : uint32_t(atoi(engine.notes[0].all.c_str() + at + 9)) - Knobs::FIRST_BUS + Knobs::SET;
    same(show(engine.buses.count(bus) ? engine.buses[bus] : -1), "200", "the bus is known before its first note");
    knobs.put(3, 1);
    double from = Player::now();
    player.turned(3);
    engine.listen(0.02);
    same(show(engine.buses[bus]), "4000", "a turned knob");
    same(engine.busAt - from < 0.003 ? "ok" : show(engine.busAt - from), "ok", "it is told right away");
}

static void testKeys() {
    auto key = [](const std::string& code) {
        try {
            auto k = Compiler::compile(split(code)).key;
            return k ? std::to_string(k->number) + " " + k->action + "|" + k->part + (k->hold ? "+" : "") : std::string("no key");
        } catch (const Mistake& m) { return std::to_string(m.line + 1) + "." + std::to_string(m.column + 1) + ": " + m.text; }
    };
    same(key("key 3 mute bass"), "3 mute|bass", "key mute");
    same(key("key 3 mute bass   # quiet"), "3 mute|bass", "key with a comment");
    same(key("key 4 tap tempo"), "4 tap|tempo", "key tap");
    same(key("key 6 type [~ cp]*2 c#4"), "6 type|[~ cp]*2 c#4", "key type");
    same(key("key 5 hold\n  hurry 2"), "5 hold|+", "key hold");
    same(key("key 5 hold bass\n  lpf 300"), "5 hold|bass+", "key hold a part");
    same(key("key 5 hold"), "1.1: say what happens while it is held on the next line, indented", "hold nothing");
    same(key("key 5 hold\n  hury 2"), "2.3: no setting called hury. hurry?", "a mistake under a key");
    same(key("key 1 stop"), "1.5: there are keys 2 to 12, like: key 3 mute bass", "key 1 is for help");
    same(key("key 3 dance"), "1.7: a key can't dance. It can: mute, solo, run, scene, hold, tap tempo, type, play, stop", "key dance");
    same(key("key 3 mute"), "1.7: mute needs the name of a part, like: key 3 mute bass", "mute nothing");
    same(key("key: bd"), "no key", "a part called key");
    same(play("key: bd", "s"), "0-1:bd", "a part called key plays");
}

// ---------------------------------------------------------------- Loudness

static void testLoudness() {
    auto sent = [](const std::vector<std::string>& code) {
        budget = 10000;
        std::string s;
        const Events events = Compiler::compile(code).pattern({0, 1});
        for (auto& c : events[0].controls)
            if (c.first.find("comp") == 0 || c.first.find("side") == 0) s += c.first + " " + writeNumber(c.second.number) + ", ";
        return s;
    };
    auto wrong = [](const std::vector<std::string>& code) { try { Compiler::compile(code); } catch (const Mistake& m) { return std::to_string(m.line) + ": " + m.text; } return std::string(); };
    same(sent({"kick: bd", "  sidechain control"}), "sidekey 1, ", "the part that leads");
    same(sent({"kick: bd", "  sidechain control", "    release .3", "  gain .8"}), "sidekey 1, siderelease .3, ", "how long the others dip");
    same(sent({"bass: x", "  compress .3", "    attack .02", "    release .1", "  sidechain .5"}), "compattack .02, comprelease .1, compress .3, sidechain .5, ", "a part with both");
    same(sent({"bass: x*4", "  sidechain <.5 1>"}), "sidechain .5, ", "and with a pattern");
    same(sent({"bass: x", "  compress .4", "  every 1: compress * .5"}), "compress .2, ", "less of it");
    same(sent({"bass: x", "  every 1", "    sidechain .7"}), "sidechain .7, ", "inside something else");
    same(wrong({"x: bd", "  sidechain contrl"}), "1: sidechain needs a number, like .5, or the word control, not contrl", "not a word it knows");
    same(wrong({"x: bd", "  sidechain .5", "    release .2"}), "2: release goes under sidechain control. It says how long all the others dip", "release of a part that dips");
    same(wrong({"x: bd", "  compress .5", "    room .2"}), "2: compress can have attack and release under it, not room", "something else under it");
    same(wrong({"x: bd", "  sidechain"}), "1: sidechain needs a value after it", "nothing after it");
    same(wrong({"x: bd", "  gain .5", "    release .2"}), "2: gain can't have lines under it", "others still can't");

    budget = 0;                                // as before anything was played
    const Global g = Compiler::compile({"global  # all of it", "  compress .4", "    release .3", "", "  low 2", "  high -1.5"}).global;
    std::string all;
    for (const Global::Setting& s : g.all) all += writeNumber(s.value()) + " ";
    same(all + (g.present && g.busy() ? "busy" : ""), ".4 .02 .3 2 0 -1.5 busy", "global");
    same(Compiler::compile({"global"}).global.busy() ? "busy" : "rests", "rests", "an empty one rests");
    knobs.put(2, .5);
    const Global k = Compiler::compile({"global", "  low knob 2 -12 to 12 at 0"}).global;
    knobs.put(2, .75);
    between(k.all[Global::LOW].value(), 6, 6, "a knob in it");
    same(Compiler::partName("global"), "", "it is not a part");
    same(wrong({"global", "  room .2"}), "1: global can have compress, low, mid and high under it, not room", "what it can't have");
    same(wrong({"global", "  release .2"}), "1: release goes under compress, further in", "release alone");
    same(wrong({"global", "  low <1 2>"}), "1: low needs one number here, or a knob, like: low knob 1 -12 to 12", "one number only");
    same(wrong({"global", "  low sine 1 2"}).substr(0, 3), "1: ", "and nothing that moves");
    same(wrong({"global", "  low 40"}), "1: low is in dB, from -24 to 24", "too much");
    same(wrong({"global", "  low 2", "    attack 1"}), "2: this line should start under the one above it", "a detail of nothing");

    Socket s;
    same(findSocket({"global", "  mid 2"}, 1, s) ? writeNumber(s.range.low) + " " + writeNumber(s.range.high) : "no", "-12 12", "a knob for the equalizer");
    same(findSocket({"kick: bd", "  sidechain control"}, 1, s) ? "yes" : "no", "no", "but none for a word");
    same(findSocket({"kick: bd", "  sidechain .5"}, 1, s) ? writeNumber(s.range.high) : "no", "1", "one for how far");

    const std::vector<Text> part = {U"bass", U"    notes 0", U"    sidechain control", U"        release .2", U"    gain .8", U"    # sidechain .5"};
    std::string rest;
    for (const Text& l : withSidechain(withoutSidechain(part, true), U".5")) rest += encode(l) + "/";
    same(rest, "bass/    notes 0/    gain .8/    # sidechain .5/    sidechain .5/", "another part leads");
    // Every word has its help, and every example works
    for (auto* words : {&SOURCES, &CHANGES, &BLOCKS}) for (const std::string& w : *words) same(helpFor(w) ? "yes" : w, "yes", "help for " + w);
    for (auto& c : CONTROLS) same(helpFor(c.first) ? "yes" : c.first, "yes", "help for " + c.first);
    for (auto& m : MOVEMENTS) same(helpFor(m, false, true) ? "yes" : m, "yes", "help for the movement " + m);
    for (const Kind& k : kinds()) {
        if (k.ready) continue;
        same(helpFor(k.word, true) ? "yes" : k.word, "yes", "help for the module " + k.word);
        for (size_t i = k.bare ? 0 : 1; i < k.dials.size(); i++) same(helpFor(k.dials[i].word, true) ? "yes" : k.dials[i].word, "yes", "help for " + k.word + " " + k.dials[i].word);
    }
    for (const Help& h : helps()) for (const std::string& e : h.examples) {
        std::string code;
        const bool inPart = h.group != Help::DETAIL || h.also.find("movement") != std::string::npos || among(h.word, "knob over to at control");
        if (h.group == Help::STEPS) code = e.find_first_of("abcdhps") != std::string::npos ? "x: " + e : "x\n  sound superpiano\n  notes " + e;
        else if (h.group == Help::PIECE || e.compare(0, 6, "global") == 0) code = e;
        else if (h.group == Help::SYNTH) code = h.word == "env" ? "synth t\n  saw .8\n  env\n  out .8" : h.word == "out" ? "synth t\n  saw .8\n  out .8" : "synth t\n  saw .8\n  env\n  " + e + "\n  out .8";
        else if (h.word == "follow") code = "synth t\n  saw .8\n  env\n  " + e + "\n  out .8";
        else if (!inPart) {                    // under the first module that has it
            for (const Kind& k : kinds()) for (const Dial& d : k.dials)
                if (code.empty() && !k.ready && (d.word == h.word || h.word == "into") && &d != &k.dials[0]) code = "synth t\n  saw .8\n  " + k.word + (k.bare ? "" : k.word == "sample" ? " bd" : " " + writeNumber(k.dials[0].preset)) + "\n    " + e + (k.role == Kind::OUT ? "" : "\n  out .8");
        } else code = std::string("x\n") + (h.group == Help::NOTES && h.word == "sound" ? "" : "  sound bd*4\n") + "  " + e;
        std::string wrong = "fine";
        try { Program p = Compiler::compile(split(code)); budget = 100000; if (!p.part.empty()) p.pattern({0, 2}); } catch (const Mistake& m) { wrong = m.text; } catch (const TooMuch&) { wrong = "too much"; }
        same(wrong, "fine", "example " + e);
    }

    // What fits where the cursor is, marked with ^
    auto fits = [](const std::string& code, size_t most = 3) {
        std::vector<std::string> l = split(code);
        int line = 0, column = 0;
        for (size_t i = 0; i < l.size(); i++) if (l[i].find('^') != std::string::npos) { line = int(i); column = int(l[i].find('^')); l[i].erase(size_t(column), 1); }
        std::string all;
        for (const Offer& o : offersAt(l, line, column, {{"bd", "breaks125", "808oh"}, {"hauler"}, {"kick", "bass"}, {"drop"}})) if (most) { all += (all.empty() ? "" : ", ") + o.put; most--; }
        return all;
    };
    same(fits("bass\n  lp^"), "lpf", "the start of a word");
    same(fits("bass\n  reverb^"), "room, size, dry", "by what it is for");
    same(fits("bass\n  lpf ^"), "800, sine 200 to 4000 over 8, knob 1 200 to 4000", "what a value can be");
    same(fits("bass\n  lpf si^"), "sine", "a movement");
    same(fits("bass\n  lpf sine 200 to 900 ov^"), "over", "inside a movement");
    same(fits("kick: b^"), "bd, breaks125", "a sound");
    same(fits("kick: bd [~ ha^]"), "hauler", "a sound between brackets");
    same(fits("bass\n  scale a1 mi^"), "minor, minorpentatonic, mixolydian", "a scale");
    same(fits("bass\n  scale a^"), "", "but not for its root");
    same(fits("bass\n  chords am^", 4), "am7, amaj7, am9, amaj9", "a chord");
    same(fits("bass\n  every 4: ha^\n"), "", "nothing like that");
    same(fits("bass\n  every 4: reve^"), "reverse, room, size", "after a colon");
    same(fits("bass\n  every 4\n    fa^"), "fast", "under a block");
    same(fits("bass\n  compress .3\n    re^"), "release", "only what goes under it");
    same(fits("bass\n  sidechain c^"), "control", "the word control");
    same(fits("te^"), "tempo", "at the left edge");
    same(fits("tempo 12^"), "", "a number needs no help");
    same(fits("bass\n  # lp^"), "", "nor does a comment");
    same(fits("bass\n  l^pf 200"), "", "nor the middle of a word");
    same(fits("synth a\n  sa^\n  out .8"), "saw, sample", "a module");
    same(fits("synth a\n  saw .8\n  lpf 500\n    r^\n  out .8"), "res", "under a module");
    same(fits("synth a\n  env\n  env\n  lpf 500 follow e^\n  out .8"), "env, env2", "what moves a knob");
    same(fits("synth a\n  lpf 500\n    slope s^"), "steep, soft", "one of a few");
    same(fits("scene drop\n  ki^"), "kick", "a part in a scene");
    same(fits("key 3 mu^"), "mute", "what a key can do");
    same(fits("key 3 mute b^"), "bass", "and to what");
    auto fader = [](const std::vector<Text>& code, double v) {
        int added;
        std::string all;
        for (const Text& l : withLoudness(code, v, added)) all += encode(l) + "/";
        return all + std::to_string(added);
    };
    same(fader({U"kick: bd*4"}, .8), "kick: bd*4/  gain .8/1", "a fader without a gain");
    same(fader({U"bass", U"    notes 0", U"    sidechain control", U"        release .2"}, .5), "bass/    notes 0/    sidechain control/        release .2/    gain .5/4", "and after other lines");
    same(fader({U"a: bd", U"  gain 1.1  # loud", U"  pan .2"}, .9), "a: bd/  gain .9  # loud/  pan .2/-1", "a number");
    same(fader({U"a: bd", U"  gain [.9 .7]*4", U"  pan .2"}, .5), "a: bd/  gain [.9 .7]*4/  gain * .5/  pan .2/2", "a pattern keeps its shape");
    same(fader({U"a: bd", U"  gain [.9 .7]*4", U"  gain * .5"}, .6), "a: bd/  gain [.9 .7]*4/  gain * .6/-1", "the second time");
    same(fader({U"a: bd", U"  every 2", U"    gain .1", U"  # gain .3"}, .6), "a: bd/  every 2/    gain .1/  # gain .3/  gain .6/4", "not what is inside or switched off");
    same(fader({U"a: bd", U"  gain knob 1 0 to 1.5 at 1"}, .6), "a: bd/  gain knob 1 0 to 1.5 at 1/-1", "a knob stays");
    same(std::to_string(sidechainLine(part, true)) + " " + std::to_string(sidechainLine(part, false)) + " " + std::to_string(sidechainLine(part, false, true)), "2 -1 5", "where it is written");
}

// ---------------------------------------------------------------- The library

static std::string joinedCode(const std::vector<Text>& all) {
    std::string s;
    for (const Text& l : all) s += (s.empty() ? "" : "/") + encode(l);
    return s;
}

static void testLibrary() {
    auto part = [](const std::string& code) { return partsOf(code)[0]; };
    auto compiles = [](const std::vector<Text>& code) -> std::string {
        std::vector<std::string> all;
        for (const Text& l : code) all.push_back(plain(l));
        try { Compiler::compile(all); return "yes"; } catch (const Mistake& m) { return m.text; }
    };
    auto idea = [](const std::string& family, const std::string& name) {
        for (const Idea& i : ideas()) if (i.family == family && i.name == name && i.kind != Idea::SOUND) return i;
        return ideas()[0];
    };
    // Everything in it can be read, and heard
    std::string wrong;
    for (const Idea& i : ideas())
        for (const std::vector<Text>& p : partsOf(i.code)) {
            std::vector<Text> code = p;
            if (i.kind == Idea::BEAT) code = withBeat(freshPart("p", i.family), p);
            if (i.kind == Idea::MELODY) code = withMelody(freshPart("p", i.family), i, {"a3 minor", "<0 0 -2 -1>"}, false);
            if (compiles(code) != "yes" || (i.kind != Idea::SOUND && dotsOf(code, 4).empty())) wrong += i.family + "/" + i.name + " ";
            // and any moves from there
            std::vector<Text> now = code;
            for (unsigned k = 0; k < 12 && i.kind != Idea::SOUND; k++) {
                const Moved m = moved(now, Move((k * 7 + k / 9 + i.name.size()) % 4), k * 31 + unsigned(i.name.size()));
                if (m.says.empty()) wrong += "(silent move) ";
                if (m.part.empty()) continue;
                if (compiles(m.part) != "yes") { wrong += i.name + " after " + m.says + ": " + joinedCode(m.part) + " "; break; }
                now = m.part;
            }
        }
    same(wrong, "", "all of the library");

    const std::vector<Text> bass = part("bass\n  notes ~ 0\n  root <a1 a1 f1 g1>\n  sound hum\n  swing 8\n  lpf knob 1 200 to 900\n  gain .9\n  # off .5\n  #   octave 2\n  # mine");
    const std::vector<Text> stabs = part("stabs\n  chords <am7 am7 fmaj7 g6>");
    const Around around = aroundOf({bass, stabs}, "bass", "");
    same(around.scale + "|" + around.follow, "a3 minor|<0 0 -2 -1>", "the chords to follow");
    same(aroundOf({stabs}, "bass", "a minor").follow, "<0 0 -2 -1>", "with a scale for the piece");
    same(aroundOf({part("x\n  chords <c em f g>")}, "bass", "").scale + aroundOf({part("x\n  chords <c em f g>")}, "bass", "").follow, "c3 major<0 2 3 -3>", "in major");
    same(aroundOf({}, "bass", "").scale, "a3 minor", "alone");
    same(joinedCode(withMelody(bass, idea("bass", "octaves"), around, false)), "bass/  notes [0 7]*4/  sound hum/  swing 8/  lpf knob 1 200 to 900/  gain .9/  # mine/  scale a1 minor/  add <0 0 -2 -1>", "a melody keeps the sound");
    same(joinedCode(withMelody(part("bass\n    notes 0\n    sound hum"), idea("bass", "octaves"), {"a minor", ""}, true)), "bass/    notes [0 7]*4/    sound hum/    octave -2", "with the scale of the piece");
    same(joinedCode(withMelody(part("t: arpy*8\n  notes 0 .. 7\n  scale c minor"), idea("arps", "shadow"), {"a3 minor", ""}, false)),
         "t: arpy/  notes 0 2 4 <7 9 6 8>/  scale c minor/  off .125/    octave 1/    gain * .6", "its own scale stays");
    same(joinedCode(withBeat(part("hats: 808oh:1*16\n  swing 8\n  gain .5\n  every 4: fast 2\n  gain * [1 .5]"), part("hats: [~ x]*4\n  drop .2"))), "hats: [~ 808oh:1]*4/  swing 8/  gain .5/  drop .2", "a beat keeps the sound");
    same(joinedCode(withBeat(part("kick: kick\n  slice 8 0 0 0 0"), part("kick: x*4"))), "kick: kick*4", "slices make room");
    same(patternOf(part("hats: [~ hh]*4 cp\n  gain .5\n  every 4: fast 2")), "hats: [~ x]*4 cp\n  every 4: fast 2\n", "what is kept of a beat");
    same(patternOf(bass), "bass\n  notes ~ 0\n  swing 8\n  # off .5\n  #   octave 2\n", "and of a melody");

    auto steps = [&](const std::string& value) { Steps16 s; return readSteps16(part("x: " + value), s) ? writeSteps16(s) : "no"; };
    same(steps("bd*4") + "|" + steps("[~ hh]*4") + "|" + steps("~ cp") + "|" + steps("bd*16"), "bd*4|[~ hh]*4|~ ~ cp ~|bd*16", "steps");
    same(steps("bd:2 hh [bd ~ ~ hh] ~") + "|" + steps("bd(3,8)"), "bd:2 hh [bd ~ ~ hh] ~|bd [~ bd] ~ bd", "several sounds");
    same(steps("<bd cp>") + steps("bd?") + steps("bd*3") + steps("[bd, hh]") + steps("bd*32"), "nononono" "no", "more than steps");
    for (int k = 1; k < 65536; k += 257) {     // all kinds of rows come back as they were
        Steps16 s(16), back;
        for (int i = 0; i < 16; i++) if (k >> i & 1) s[size_t(i)] = i % 5 ? "a1" : "b1";
        if (!readSteps16(part("x: " + writeSteps16(s)), back) || back != s) { same(writeSteps16(s), "", "steps there and back"); break; }
    }

    std::vector<Text> lines = part("a\n  notes 0\n  off .5\n    octave 1\n\n    gain .5\n  room .2");
    switchLines(lines, groupsOf(lines)[1]);
    same(joinedCode(lines), "a/  notes 0/  # off .5/  #   octave 1//  #   gain .5/  room .2", "a line off");
    same(std::to_string(groupsOf(lines).size()) + groupsOf(lines)[1].word + (groupsOf(lines)[1].off ? " off" : ""), "3off off", "it is still a line");
    switchLines(lines, groupsOf(lines)[1]);
    same(joinedCode(lines), "a/  notes 0/  off .5/    octave 1//    gain .5/  room .2", "and on");
    same(joinedCode(moved(part("a: x\n  notes 0 2\n  # off .5\n  #   octave 1"), FULLER, 1).part), "a: x/  notes 0 2/  off .5/    octave 1", "fuller switches it on");
    same(joinedCode(moved(part("a: x\n  notes 0 2\n  off .5\n    octave 1"), THINNER, 1).part), "a: x/  notes 0 2/  # off .5/  #   octave 1", "thinner switches it off");
    same(moved(part("a: x\n  notes 0 2"), THINNER, 1).says, "that is as thin as it gets", "no thinner");
    for (unsigned k = 0; k < 50; k++) {        // the rhythm stays, and the first note
        const std::string n = plain(moved(part("a: x\n  notes 0 [2 4]*2 ~ <7 9>!2 0(3,8)"), ANOTHER, k).part[1]);
        std::string shape;
        for (size_t i = 0; i < n.size(); i++) if (!isdigit(static_cast<unsigned char>(n[i])) && !(n[i] == '-' && i + 1 < n.size() && isdigit(static_cast<unsigned char>(n[i + 1])))) shape += n[i];
        if (shape != "  notes  [ ]* ~ < >! (,)" || n.compare(0, 9, "  notes 0") != 0 || n.find("]*2") == std::string::npos || n.find("(3,8)") == std::string::npos) { same(n, "", "other notes"); break; }
    }

    // One scale for the piece
    same(Compiler::compile({"scale a minor"}).scale, "a minor", "the scale of the piece");
    auto key = [](const std::vector<std::string>& code) {
        budget = 10000;
        std::vector<double> keys;
        pitches(Compiler::compile(code).pattern({0, 1})[0].controls, keys);
        return int(keys[0]);
    };
    Compiler::home() = "a minor";
    between(key({"x", "  notes 2", "  sound a"}), 60, 60, "in the scale of the piece");
    between(key({"x", "  notes 2", "  sound a", "  octave -1"}), 48, 48, "an octave down");
    between(key({"x", "  notes 2", "  sound a", "  scale c major"}), 52, 52, "or in its own");
    between(key({"x", "  notes 2", "  sound a", "  root c4"}), 62, 62, "or with a root");
    between(key({"x", "  notes c5", "  sound a"}), 72, 72, "and a named note stays");
    Compiler::home().clear();
    between(key({"x", "  notes 2", "  sound a"}), 62, 62, "without one");
    std::string says;
    try { Compiler::compile({"scale a funny"}); } catch (const Mistake& m) { says = m.text.substr(0, 28); }
    same(says, "I don't know the scale funny", "a scale that isn't one");
}

static std::string sceneText(const std::string& code) {
    try {
        const auto s = Compiler::compile(split(code)).scene;
        if (!s) return "no scene";
        std::string all = s->name + ":";
        for (auto& p : s->parts) all += " " + p.name + (p.changes ? "+" : "") + "@" + std::to_string(p.line + 1);
        return all;
    } catch (const Mistake& m) { return std::to_string(m.line + 1) + "." + std::to_string(m.column + 1) + ": " + m.text; }
}

static void testScenes() {
    same(sceneText("scene drop\n  kick\n\n  hats   # all of it\n  stabs\n    lpf 400\n    gain .5"), "drop: kick@2 hats@4 stabs+@5", "a scene");
    same(sceneText("scene drop: kick hats"), "drop: kick@1 hats@1", "on one line");
    same(sceneText("scene drop\n  kick hats: gain .5\n  bass"), "drop: kick+@2 hats+@2 bass@3", "several parts on a line");
    same(sceneText("scene drop: kick\n  hats\n    every 4: fast 2"), "drop: kick@1 hats+@2", "a change with lines of its own");
    same(sceneText("scene drop"), "1.1: say which parts play, each on a line under it, indented", "an empty scene");
    same(sceneText("scene the drop\n  kick"), "1.11: a scene has one word for a name, and its parts on the lines below", "two words");
    same(sceneText("scene drop\n  kick\n  kick"), "3.3: kick is in this scene already", "twice");
    same(sceneText("scene drop\n  kick\n  gain .5"), "3.8: to change gain here, put that on the next line, further in", "a setting as a part");
    same(sceneText("scene drop\n  kick\n    hury 2"), "3.5: no setting called hury. hurry?", "a mistake under a part");
    same(sceneText("scene drop\n  kick\n hats"), "3.2: this line should start under the one above it", "a crooked line");
    same(sceneText("scene d.p\n  kick"), "1.7: a scene's name has only letters and digits, like: scene drop", "an odd name");
    same(sceneText("scene: bd"), "no scene", "a part called scene");
    same(play("scene: bd", "s"), "0-1:bd", "it plays");
    auto key = Compiler::compile({"key 5 scene drop"}).key;
    same(key->action + "|" + key->part, "scene|drop", "a key for a scene");

    Engine engine;
    Player player(engine.port(), engine.port());
    auto sounds = [&](const std::string& s) {
        std::vector<Engine::Note> all;
        for (auto& n : engine.notes) if (n.all.find(std::string("s\0\0\0", 4) + s) != std::string::npos) all.push_back(n);
        return all;
    };
    auto cue = [&](const std::string& code) {
        Cue c;
        const auto s = Compiler::compile(split(code)).scene;
        for (auto& p : s->parts) {
            c.parts[p.name] = arriving(p.name + ": " + (p.name == "a" ? "sn*8" : p.name == "b" ? "hh*8" : "cp*8"), 9);
            if (p.changes) c.changes[p.name] = p.change;
        }
        player.cue(c);
    };
    player.tempo(240);
    player.play("a", Compiler::compile({"a: bd*8"}).pattern, 1);
    player.play("b", Compiler::compile({"b: hh*8"}).pattern, 2);
    engine.listen(0.3);
    cue("scene x\n  a\n    fast 2\n  c");
    const double due = player.cueDue();
    engine.listen(due - Player::now() + 0.95);
    auto a = sounds("bd"), b = sounds("hh"), c = sounds("cp");
    same(sounds("sn").empty() ? "ok" : "no", "ok", "a part that plays stays as it is");
    same(b.empty() ? "none" : show(b.back().bar), "0.875", "a part that is not in it plays up to the bar");
    same(c.empty() ? "none" : show(c[0].bar), "1", "a new one starts at the bar");
    const double wall = Engine::clock() - Player::now();
    same(!c.empty() && std::fabs(c[0].at - wall - due) < 0.001 ? "ok" : "no", "ok", "when it said");
    int first = 0, second = 0;
    for (auto& n : a) (n.bar < 1 ? first : second) += n.bar < 2;
    same(std::to_string(first) + " " + std::to_string(second), "8 16", "the change counts from the bar on");
    cue("scene y: b");
    engine.listen(player.cueDue() - Player::now() + 0.5);
    engine.notes.clear();
    engine.listen(0.4);
    same(std::string(sounds("bd").empty() ? "" : "a") + (sounds("hh").empty() ? "" : "b") + (sounds("cp").empty() ? "" : "c"), "b", "then the next scene");
    player.play("a", Compiler::compile({"a: bd*8"}).pattern, 3);
    cue("scene x\n  a\n    fast 2");
    player.stop();                             // before its bar
    engine.listen(0.1);
    engine.notes.clear();
    player.start();
    engine.listen(0.5);
    same(sounds("hh").empty() && !sounds("bd").empty() ? show(sounds("bd")[0].bar) + " " + show(sounds("bd")[1].bar) : "no", "0 0.0625", "stop brings it at once, play starts it");
    player.pause();
    cue("scene y: b");
    same(std::to_string(player.state()), std::to_string(Player::PLAYING), "from a pause it goes on");
    player.uncue();
    engine.listen(0.1);
    cue("scene z\n  a\n    fast 256\n    fast 256\n    fast 256");
    engine.listen(player.cueDue() - Player::now() + 0.3);
    same(player.troubles().empty() && player.orbit("a") >= 0 ? "ok" : "no", "ok", "a change that is too much never takes the part away");
    player.stop();
    player.play("a", Compiler::compile({"a: bd*8"}).pattern, 4);
    engine.listen(0.1);
    engine.notes.clear();
    engine.listen(0.4);
    between(sounds("bd").size(), 2, 5, "a part on its own is in no scene");
}

static std::string joined(const std::vector<std::string>& lines) {
    std::string s;
    for (auto& l : lines) s += l + "\n";
    return s;
}
static std::string wrong(const std::string& code) {
    try { Compiler::compile(split(code)); } catch (const Mistake& m) { return std::to_string(m.line + 1) + "." + std::to_string(m.column + 1) + ": " + m.text; }
    return "nothing";
}

static void testPatches() {
    const std::string code = "synth hauler # the big one\n  saw .8\n  saw .6\n    detune .12\n    into drive\n  # dark\n  lpf 550 follow env .5 follow lfo -.2\n"
                             "    res .3\n  drive .2 # warm\n  room .3\n  env\n    decay .4\n  lfo 8\n    shape tri\n  out .8\n    release .2\n";
    Patch p = Patch::read(split(code));
    same(joined(p.write()), code, "a synth is written as it was read");
    same(p.goesInto(*p.find("saw")) + " " + p.goesInto(*p.find("saw2")), "lpf drive", "where sources go");

    p.remove("saw");
    same(p.find("saw")->into, "drive", "the second saw becomes the first");
    same(p.add("lfo") + p.add("sine") + p.add("room") + p.add("out"), "lfo2sine", "adding");
    same(std::to_string(p.follow("lfo2", "lpf", 1)) + std::to_string(p.follow("lfo2", "lpf", 1)) + std::to_string(p.follow("saw", "lpf", 0)) +
         std::to_string(p.follow("env", "room", 0)), "1000", "wires that are possible");
    p.remove("lfo");
    same(p.write()[7], "    res .3 follow lfo .3", "a wire stays on its mover");
    same(p.moveBefore("drive", "lpf") ? p.chain()[0]->id : "", "drive", "changing the order");
    std::vector<std::string> again = p.write();
    same(joined(Patch::read(again).write()), joined(again), "a changed synth can be read");

    auto words = [](const std::vector<Atom>& d) { std::string s; for (auto& a : d) s += a.word + (a.word.empty() ? show(a.number) : "") + " "; return s; };
    std::string before = words(p.description());
    p.find("lpf")->dials[0].value = 900;
    same(words(p.description()), before, "turning a knob builds nothing");
    p.follow("env", "drive", 0);
    same(words(p.description()) == before ? "same" : "new", "new", "a new wire does");

    Controls c;
    c["cutoff"] = Atom(16000);
    c["gain"] = Atom(.9);
    c["room"] = Atom(.7);
    p.prepare(c, .5);
    same(show(c["zz_lpf_lpf"].number) + " " + std::to_string(c.count("cutoff")) + " " + show(c["gain"].number) + " " + show(c["room"].number) + " " +
         show(c["size"].number) + " " + show(c["held"].number) + " " + show(c["sustain"].number) + " " + c["s"].word,
         "1 0 0.9 0.7 0.6 0.5 0.73 z_hauler", "what a note carries");

    for (const Kind& k : kinds()) {            // every module can be added, written and read
        Patch all = Patch::read({"synth a", "  sine .5"});
        if (k.role != Kind::OUT) all.add(k.word);
        for (Module& m : all.modules) for (size_t i = 0; i < m.dials.size(); i++) { m.dials[i].written = true; if (k.dials.size() > i && m.kind == &k) m.dials[i].value = k.dials[i].toValue(.37); }
        std::vector<std::string> lines = all.write();
        same(joined(Patch::read(lines).write()), joined(lines), k.word);
    }

    Patch drum = Patch::read({"synth a", "  sample 909"});
    drum.seconds["sample"] = 2;
    Controls hit;
    drum.prepare(hit, .1, 12);
    same(show(hit["held"].number), "1", "a sample plays to its end, an octave up in half the time");
    hit = {{"sustain", Atom(.2)}};
    drum.prepare(hit, .1);
    same(show(hit["held"].number), "0.2", "unless there is a length");

    drum = Patch::read({"synth a", "  sample 909", "    begin .5"});
    drum.seconds["sample"] = 2;
    hit = {{"begin", Atom(.25)}, {"end", Atom(.5)}};
    drum.prepare(hit, .1);
    same(show(hit["zz_sample_begin"].number) + " " + show(hit["zz_sample_end"].number) + " " + show(hit["held"].number), "0.625 0.75 0.25", "slices of a piece");

    {                                          // a click, then a low tone in the second half
        std::string path = "/tmp/slop2-test.wav", head = "RIFF____WAVEfmt ";
        auto number = [&](uint32_t v, int bytes) { for (int i = 0; i < bytes; i++) head += char(v >> 8 * i); };
        number(16, 4); number(1, 2); number(2, 2); number(44100, 4); number(176400, 4); number(4, 2); number(16, 2);
        head += "data";
        number(176400, 4);
        std::ofstream file(path, std::ios::binary);
        file << head;
        for (int i = 0; i < 44100; i++) {
            int16_t v = i < 20 ? 30000 : i > 22050 ? int16_t(20000 * std::sin(i * 2 * M_PI * 110 / 44100)) : 0;
            for (int c = 0; c < 2; c++) file.write(reinterpret_cast<char*>(&v), 2);
        }
        file.close();
        Landscape l = Landscape::of(readWave(path, true));
        same(show(l.seconds) + (l.peaks[0] > .9 ? " click" : "") + (l.peaks[100] < .01 ? " silence" : "") + (l.peaks[300] > .5 ? " tone" : "") +
             (l.at(300, 2) > .8 || l.at(300, 3) > .8 ? " low" : "") + (l.at(300, 19) < .3 ? " only" : ""), "1 click silence tone low only", "a landscape");
        remove(path.c_str());
    }

    same(wrong("synth"), "1.1: a synth needs a name, like: synth hauler", "no name");
    same(wrong("synth a\n  swa .5"), "2.3: no module called swa. saw?", "module");
    same(wrong("synth a\n  zzzz .5").substr(0, 37), "2.3: no module called zzzz. There are", "module like no other");
    same(wrong("synth a\n  lpf\n    rse .5"), "3.5: lpf has no rse. res?", "dial, misspelled");
    same(wrong("synth a\n  saw\n    res .5"), "3.5: saw has no res. It has: octave, tune, detune, into", "dial");
    same(wrong("synth a\n  saw 3"), "2.7: level goes from 0 to 1", "range");
    same(wrong("synth a\n  saw\n  lpf 900 follow env .5"), "3.18: there is no mover called env here. Add a line like: env", "no mover");
    same(wrong("synth a\n  saw\n    into lpf"), "3.10: there is no effect called lpf here", "no effect");
    same(wrong("synth a\n  lpf 900"), "1.1: this synth makes no sound yet. Add a line like: saw", "no source");
    same(wrong("synth a\n  saw\n  lpf 900 follow"), "3.11: follow needs a mover, like: follow env .5", "follow alone");
    same(wrong("synth a\n  saw\n"), "nothing", "a small synth is fine");
}

static std::vector<Text> texts(const std::string& code) {
    std::vector<Text> out;
    for (const std::string& l : split(code)) out.push_back(decode(l));
    return out;
}
static std::string joined(const std::vector<Text>& all) {
    std::string out;
    for (const Text& l : all) out += (out.empty() ? "" : "/") + encode(l);
    return out;
}
static std::string tidy(const std::string& code) {
    std::vector<int> from;
    const std::vector<Text> was = texts(code), is = tidied(was, from), again = tidied(is, from);
    if (is != again) return "not the same the second time";
    tidied(was, from);
    std::multiset<Text> a, b;                  // nothing may get lost
    for (const Text& l : was) if (!blank(l)) a.insert(l);
    for (size_t i = 0; i < is.size(); i++) {
        if (!blank(is[i])) b.insert(is[i]);
        if (from[i] >= 0 && was[size_t(from[i])] != is[i]) return "a line is from somewhere else";
    }
    return a == b ? joined(is) : "lines are lost";
}
static void testWords() {
    const Text kick = U"kick: bd*4\n  gain .8\n    \n  every 2\n    fast 2\n";
    auto on = [](const Text& t, const Text& w) { return saysWord(t, w) ? std::string("on") : std::string("off"); };
    same(on(kick, U"mute"), "off", "not muted");
    const Text silent = withWord(kick, U"mute", true);
    same(encode(silent.substr(0, 27)), "kick: bd*4\n  mute\n  gain .8", "mute goes under the name");
    same(on(silent, U"mute") + on(silent, U"solo"), "onoff", "muted");
    same(encode(withWord(silent, U"mute", false)), encode(kick), "and goes without a trace");
    same(encode(withWord(U"a: bd\n", U"solo", true)), "a: bd\n  solo\n", "a part of one line");
    same(encode(withWord(U"a\n      sound bd\n", U"solo", true)), "a\n      solo\n      sound bd\n", "as far in as the others");
    same(on(U"a: bd\n  # mute\n", U"mute") + on(U"a: bd\n  mute # for now\n", U"mute") + on(U"a: bd\n  every 2\n    mute\n", U"mute") + on(U"a: mute\n", U"mute") + on(U"a: bd\n  muted\n", U"mute"), "offonoffoffoff", "what counts as mute");
    same(play("a: bd\n  mute\n  room .2", ""), play("a: bd\n  room .2", ""), "the pattern goes on");
    same(play("a: bd\n  mute .5", ""), "line 2.8: mute needs nothing after it", "mute alone");
    same(play("a: bd\n  every 2\n    solo", ""), "line 3.5: solo goes right under the name of a part", "too far in");

    auto heard = [](const std::map<std::string, Text>& code, const std::set<std::string>& away) {
        std::string all;
        for (auto& p : silenced(code, away)) if (!p.second) all += p.first;
        return all;
    };
    const Text plays = U"x: bd\n", mute = U"x: bd\n  mute\n", solo = U"x: bd\n  solo\n", both = U"x: bd\n  mute\n  solo\n";
    same(heard({{"a", plays}, {"b", mute}, {"c", plays}}, {}), "ac", "one is muted");
    same(heard({{"a", plays}, {"b", mute}, {"c", solo}}, {}), "c", "one alone");
    same(heard({{"a", solo}, {"b", mute}, {"c", solo}}, {}), "ac", "two alone");
    same(heard({{"a", plays}, {"b", both}}, {}), "b", "alone though it is muted");
    same(heard({{"a", plays}, {"b", mute}, {"c", solo}}, {"c"}), "a", "alone, but not in this scene");

    same(decibels(1) + " " + decibels(1.5) + " " + decibels(.5) + " " + decibels(.8) + " " + decibels(0), "0 +14.1 -24.1 -7.8 off", "dB");
}

static void testOrder() {
    const std::string piece = "tempo 90\n\nsynth x\n  saw\n\n# low\nsynth low\n  sine\n\nbass\n  sound low\n\nlead: low*4\nkick: bd";
    same(tidy(piece), "tempo 90//bass/  sound low/# low/synth low/  sine//lead: low*4/kick: bd//synth x/  saw", "sounds go under their parts");
    same(tidy("a: x y\nb: x\nsynth y\n  saw\nsynth x\n  sine"), "a: x y/synth y/  saw/synth x/  sine//b: x", "two sounds of one part");
    same(tidy("a: x\nsynth x\n  saw\n\nb: bd"), "a: x/synth x/  saw//b: bd", "a tidy piece stays");
    same(tidy("synth x\n  saw"), "synth x/  saw", "only a sound");
    same(tidy(""), "", "nothing at all");
    const Shape s = shapeOf(texts(piece + "\n\nscene a\n  bass lead"));
    same(s.find(Shape::SOUND, "low")->users.size() == 2 ? s.find(Shape::SOUND, "low")->users[1] : "", "lead", "who plays a sound");
    same(s.find(Shape::SOUND, "x")->users.empty() ? "none" : "some", "none", "a sound nobody plays");
    same(shapeOf(texts("a: x\n\nsynth x\n  saw")).units[1].tied ? "tied" : "loose", "tied", "under its part");

    const std::string drop = "scene drop\n  kick hats   # all\n  stabs\n    lpf 400\n    every 4\n      fast 2\n  bass: gain .5";
    same(joined(withoutPart(texts(drop), "hats")), "scene drop/  kick   # all/  stabs/    lpf 400/    every 4/      fast 2/  bass: gain .5", "out of a scene");
    same(joined(withoutPart(texts(drop), "kick")), "scene drop/  hats   # all/  stabs/    lpf 400/    every 4/      fast 2/  bass: gain .5", "the first of a line");
    same(joined(withoutPart(texts(drop), "stabs")), "scene drop/  kick hats   # all/  bass: gain .5", "with its lines");
    same(joined(withPart(texts("scene a\n  kick"), "hats")), "scene a/  kick hats", "into a scene");
    same(joined(withPart(texts("scene a\n    kick\n      lpf 300"), "hats")), "scene a/    kick/      lpf 300/    hats", "not to one that is changed");
    same(joined(withPart(texts("scene a"), "hats")), "scene a/  hats", "into an empty one");
    same(joined(withPart(texts("scene a: kick"), "hats")), "scene a: kick/  hats", "into one on a line");
    same(joined(withoutPart(texts("scene a: kick hats"), "hats")), "scene a: kick", "out of one on a line");
    same(joined(changesIn(texts(drop), "stabs")), "lpf 400/every 4/  fast 2", "what a scene does");
    same(joined(changesIn(texts(drop), "bass")), "gain .5", "after a colon");
    same(joined(changesIn(texts(drop), "kick")), "", "nothing");
    const std::vector<Text> moved = withPart(texts("scene a\n  stabs kick"), "stabs", changesIn(texts(drop), "stabs"));
    same(joined(moved), "scene a/  kick/  stabs/    lpf 400/    every 4/      fast 2", "with its lines into another");
    same(sceneText(encode(moved[0]) + "\n  kick\n  stabs\n    lpf 400\n    every 4\n      fast 2"), "a: kick@2 stabs+@3", "which can be read");
    std::set<std::string> taken = {"drop", "drop2", "a"};
    auto is = [&](const std::string& n) { return taken.count(n) > 0; };
    same(copyName("drop", is) + copyName("drop2", is) + copyName("a", is), "drop3drop3a2", "names of copies");
}

int main() {
    testPatches();
    testEditor();
    testKeyboard();
    testPlayer();
    testPause();
    testArrival();
    testShelf();
    testStick();
    testSharing();
    testKnobs();
    testSockets();
    testKeys();
    testScenes();
    testLoudness();
    testLibrary();
    // Rhythms
    rhythm("bd", "0-1:bd");
    rhythm("909*4", "0-0.25:909 0.25-0.5:909 0.5-0.75:909 0.75-1:909");
    rhythm("bd ~ cp -", "0-0.25:bd 0.5-0.75:cp");
    rhythm("bd [cp hh]", "0-0.5:bd 0.5-0.75:cp 0.75-1:hh");
    rhythm("<bd cp> hh", "0-0.5:bd 0.5-1:hh 1-1.5:cp 1.5-2:hh", 0, 2);
    rhythm("<bd cp hh>", "4-5:cp 5-6:hh", 4, 6);
    rhythm("<bd cp>*2", "0-0.5:bd 0.5-1:cp");
    rhythm("bd/2", "2-4:bd", 1, 4);
    rhythm("bd!3 cp", "0-0.25:bd 0.25-0.5:bd 0.5-0.75:bd 0.75-1:cp");
    rhythm("bd ! cp", "0-0.3333:bd 0.3333-0.6667:bd 0.6667-1:cp");
    rhythm("bd@3 cp", "0-0.75:bd 0.75-1:cp");
    rhythm("bd _ _ cp", "0-0.75:bd 0.75-1:cp");
    rhythm("<bd@2 cp>", "0-2:bd 2-3:cp 3-5:bd", 0, 4);
    rhythm("[bd, hh*2]", "0-1:bd 0-0.5:hh 0.5-1:hh");
    rhythm("bd, hh hh", "0-1:bd 0-0.5:hh 0.5-1:hh");
    rhythm("bd(3,8)", "0-0.125:bd 0.375-0.5:bd 0.75-0.875:bd");
    rhythm("bd(3,8,2)", "0.125-0.25:bd 0.5-0.625:bd 0.75-0.875:bd");
    rhythm("bd(5,8)", "0-0.125:bd 0.25-0.375:bd 0.375-0.5:bd 0.625-0.75:bd 0.75-0.875:bd");
    rhythm("bd(<1 2>,4)", "0-0.25:bd 1-1.25:bd 1.5-1.75:bd", 0, 2);
    rhythm("{bd cp hh}%4", "0-0.25:bd 0.25-0.5:cp 0.5-0.75:hh 0.75-1:bd 1-1.25:cp 1.25-1.5:hh 1.5-1.75:bd 1.75-2:cp", 0, 2);
    rhythm("{bd cp, hh oh sn}", "0-0.5:bd 0-0.5:hh 0.5-1:cp 0.5-1:oh 1-1.5:bd 1-1.5:sn 1.5-2:cp 1.5-2:hh", 0, 2);
    rhythm("bd*<1 2>", "0-1:bd 1-1.5:bd 1.5-2:bd", 0, 2);
    rhythm("[bd cp]*2 hh", "0-0.125:bd 0.125-0.25:cp 0.25-0.375:bd 0.375-0.5:cp 0.5-1:hh");
    rhythm("[~ bd]*2", "0.25-0.5:bd 0.75-1:bd");
    rhythm("~", "");
    same(play("a: 808oh:1 808oh:<2 3>", "s n", 1, 2), "1-1.5:808oh:1 1.5-2:808oh:3", "sample numbers");
    same(play("a: hh*2 # quiet", "s"), "0-0.5:hh 0.5-1:hh", "comment");
    between(count("a: hh*16?", 16), 90, 166, "hh*16? plays about half");
    between(count("a: hh*16?0.1", 16), 210, 250, "hh*16?0.1 leaves out few");
    same(play("a: hh*16?", "", 3, 5), play("a: hh*16?", "", 3, 5), "chance repeats itself");
    between(count("a: [bd | bd*2 | bd*3]", 30), 40, 80, "| picks one");

    // Notes
    part("  notes 0 2 4\n  scale a1 minor\n  sound x", "s pitch", "0-0.3333:x:33 0.3333-0.6667:x:36 0.6667-1:x:40");
    part("  sound x\n  scale a1 minor\n  notes 0 2 4", "s pitch", "0-0.3333:x:33 0.3333-0.6667:x:36 0.6667-1:x:40");
    part("  sound x\n  notes -1 7 -8\n  scale c major", "pitch", "0-0.3333:47 0.3333-0.6667:60 0.6667-1:35");
    part("  sound x\n  notes c4 eb4 c#4 a", "pitch", "0-0.25:60 0.25-0.5:63 0.5-0.75:61 0.75-1:57");
    part("  sound x\n  notes 0 3 -2\n  root <a1 f1>", "pitch", "1-1.333:29 1.333-1.667:32 1.667-2:27", 1, 2);
    part("  sound x\n  notes 0\n  scale <a1 c2> <minor major>\n  add 2", "pitch", "0-1:36 1-2:40", 0, 2);
    part("  sound x\n  chords <am7 fmaj7 g6>", "pitch", "0-1:57,60,64,67 1-2:53,57,60,64 2-3:55,59,62,64", 0, 3);
    part("  sound x\n  chords bb7 b7\n  octave 1", "pitch", "0-0.5:70,74,77,80 0.5-1:71,75,78,81");
    part("  sound x\n  chords am7\n  notes 0 1 4 -1", "pitch", "0-0.25:57 0.25-0.5:60 0.5-0.75:69 0.75-1:55");
    part("  sound x\n  chords am\n  rhythm t ~ t f", "pitch", "0-0.25:57,60,64 0.5-0.75:57,60,64");
    part("  sound x\n  notes 0 1\n  transpose 12", "pitch", "0-0.5:72 0.5-1:73");
    part("  sound bd*4\n  notes <0 5>", "s pitch", "0-0.25:bd:60 0.25-0.5:bd:60 0.5-0.75:bd:60 0.75-1:bd:60");
    part("  sound bd cp\n  notes 0 1 2 3", "s pitch", "0-0.25:bd:60 0.25-0.5:bd:61 0.5-0.75:cp:62 0.75-1:cp:63");
    part("  sound x\n  notes 0 .. 3", "pitch", "0-0.25:60 0.25-0.5:61 0.5-0.75:62 0.75-1:63");
    part("  sound x\n  notes 2..0", "pitch", "0-0.3333:62 0.3333-0.6667:61 0.6667-1:60");
    part("  sound arpy\n  n 0 2", "s n pitch", "0-0.5:arpy:0: 0.5-1:arpy:2:");
    part("  sound x\n  notes saw 0 to 4 steps 4\n  scale c4 major", "pitch", "0-0.25:60 0.25-0.5:62 0.5-0.75:64 0.75-1:65");

    // Settings and movements
    part("  sound bd*2\n  gain .8 .5\n  lpf 200", "gain cutoff", "0-0.5:.8:200 0.5-1:.5:200");
    part("  sound bd*2\n  gain [.9 .7]*2", "gain", "0-0.5:.9 0.5-1:.9");
    part("  sound bd*4\n  lpf saw 100 to 500", "cutoff", "0-0.25:100 0.25-0.5:200 0.5-0.75:300 0.75-1:400");
    part("  sound bd\n  lpf sine 200 to 900 over 8", "cutoff", "0-1:550 1-2:797.5 2-3:900", 0, 3);
    part("  sound bd*2\n  gain .5\n  gain * 1 2\n  speed + 1", "gain speed", "0-0.5:0.5:2 0.5-1:1:2");
    part("  sound bd\n  vowel a", "vowel", "0-1:a");

    // Changes
    part("  sound a b\n  fast 2", "s", "0-0.25:a 0.25-0.5:b 0.5-0.75:a 0.75-1:b");
    part("  sound a b\n  slow 2", "s", "0-1:a 1-2:b", 0, 2);
    part("  sound a b c\n  reverse", "s", "0-0.3333:c 0.3333-0.6667:b 0.6667-1:a");
    part("  sound a b\n  every 4\n    reverse", "s", "2-2.5:a 2.5-3:b 3-3.5:b 3.5-4:a", 2, 4);
    part("  sound a b\n  every 2: fast 2", "s", "0-0.5:a 0.5-1:b 1-1.25:a 1.25-1.5:b 1.5-1.75:a 1.75-2:b", 0, 2);
    part("  sound a\n  every 1\n    gain .5\n    off .5: gain .2", "gain", "0-1:.5 0.5-1.5:.2");
    part("  sound hh*4\n  swing 2 .25", "", "0-0.25 0.375-0.625 0.5-0.75 0.875-1.125");
    part("  sound hh*8\n  swing 4", "", "0-0.125 0.1667-0.2917 0.25-0.375 0.4167-0.5417 0.5-0.625 0.6667-0.7917 0.75-0.875 0.9167-1.042");
    part("  sound a b c d\n  iter 4", "s", "1-1.25:b 1.25-1.5:c 1.5-1.75:d 1.75-2:a", 1, 2);
    part("  sound a b\n  palindrome", "s", "0-0.5:a 0.5-1:b 1-1.5:b 1.5-2:a", 0, 2);
    part("  sound a b\n  repeat 2", "s", "0-0.25:a 0.25-0.5:a 0.5-0.75:b 0.75-1:b");
    part("  sound a b c d\n  linger .25", "s", "0-0.25:a 0.25-0.5:a 0.5-0.75:a 0.75-1:a");
    part("  sound a\n  chop 2", "begin end", "0-0.5:0:0.5 0.5-1:0.5:1");
    part("  sound a b\n  striate 2", "s begin", "0-0.25:a:0 0.25-0.5:b:0 0.5-0.75:a:0.5 0.75-1:b:0.5");
    part("  sound br\n  slice 4 0 2", "s begin end", "0-0.5:br:0:0.25 0.5-1:br:0.5:0.75");
    part("  sound br\n  loopat 2", "speed unit", "0-2:0.5:c", 0, 2);
    part("  sound a*2\n  mask <1 0>", "", "0-0.5 0.5-1", 0, 2);
    part("  sound a\n  steps 2", "s", "0-0.5:a 0.5-1:a");
    part("  sound a\n  euclid 3 8", "s", "0-0.125:a 0.375-0.5:a 0.75-0.875:a");
    part("  sound a b\n  early .25", "s", "0.25-0.75:b 0.75-1.25:a");
    part("  sound a\n  echo 2 .25 .5", "gain", "0-1: 0.25-1.25:0.5 0.5-1.5:0.25");
    part("  sound a\n  layer\n    octave 1", "pitch", "0-1: 0-1:72");
    part("  sound a\n  right: speed 2", "pan speed", "0-1:0: 0-1:1:2");
    part("  sound a b\n  chunk 2: gain .5", "gain", "0-0.5:.5 0.5-1: 1-1.5: 1.5-2:.5", 0, 2);
    part("  sound a b\n  when <0 1>: reverse", "s", "0-0.5:a 0.5-1:b 1-1.5:b 1.5-2:a", 0, 2);
    part("  sound a b c d\n  inside 2: reverse", "s", "0-0.25:b 0.25-0.5:a 0.5-0.75:d 0.75-1:c");
    part("  sound a b\n  hurry 2", "s speed", "0-0.25:a:2 0.25-0.5:b:2 0.5-0.75:a:2 0.75-1:b:2");
    part("  notes 0 1\n  sound x\n  every 1\n    octave 1\n    octave 1", "pitch", "0-0.5:84 0.5-1:85");
    between(count("a: hh*16\n  drop", 16), 90, 166, "drop");
    same(std::to_string(count("a: hh*16\n  sometimes: speed 2", 16)), "256", "sometimes keeps every note");
    same(std::to_string(count("a: hh*4\n  shuffle 4", 8)), "32", "shuffle keeps every note");
    same(std::to_string(count("a: hh*4\n  scramble 4", 8)), "32", "scramble keeps the slots full");

    // Asking in small pieces gives the same notes as asking once.
    for (std::string code : {"a: [bd cp]*3 hh?\n  swing 4\n  every 3\n    reverse", "a: bd(<3 5>,8)\n  off .125\n    speed 2\n  chunk 4: chop 2"}) {
        size_t n = 0;
        Program p = Compiler::compile(split(code));
        budget = 1000000;
        for (int i = 0; i < 6 * 37; i++) for (const Event& e : p.pattern({Frac(i, 37), Frac(i + 1, 37)})) n += e.starts();
        same(std::to_string(n), std::to_string(count(code, 6)), "in pieces: " + code);
    }

    same(play("\na: bd\n\n  every 1\n\n    fast 2\n\n\n", ""), "0-0.5 0.5-1", "blank lines");

    // Tempo
    same(show(Compiler::compile({"tempo 124"}).tempo), "124", "tempo");

    // Mistakes
    same(play("a: bd\n  romo .2", ""), "line 2.3: no setting called romo. room?", "misspelled word");
    same(play("a: bd [cp", ""), "line 1.7: this [ is never closed with ]", "open bracket");
    same(play("a: bd ]", ""), "line 1.7: this ] closes nothing", "closing bracket");
    same(play("a: bd\n  room", ""), "line 2.3: room needs a value after it", "no value");
    same(play("a: bd\n  room big", ""), "line 2.8: room needs numbers, not big", "not a number");
    same(play("a: bd\n  every 4", ""), "line 2.3: say what every should do on the next line, indented", "every alone");
    same(play("a\n  sound x\n  chords h7", ""), "line 3.10: I don't know the chord h7", "chord");
    same(play("a\n  sound x\n  scale a1 mnor", ""), "line 3.12: I don't know the scale mnor. Some that I know: major, minor, dorian, blues", "scale");
    same(play("a\n  notes 0 1", ""), "line 1.1: this part has no sound yet. Add a line like: sound superpiano", "no sound");
    same(play("room .2", ""), "line 1.1: indent this line, so that it belongs to the part above", "not indented");
    same(play("kick bd*4", ""), "line 1.1: a part starts with its name, like: kick: bd*4", "no colon");
    same(play("a: bd\n  room .2\n    size .4", ""), "line 3.5: room can't have lines under it", "too deep");
    same(play("a: bd*400*400", ""), "that is too much to play", "too much");
    same(play("a: bd*9999", ""), "that is too much to play", "too fast");
    same(play("a: bd\n  lpf sine 200", ""), "line 2.15: a movement needs two ends, like: sine 200 to 900", "movement");
    same(play("a\n  sound bd\n  notes rand 7 to 7.5", "pitch"), "0-1:67", "a movement goes along with a sound");
    same(play("a\n  notes rand 0 to 7", ""), "line 1.1: this part has no sound yet. Add a line like: sound superpiano", "a movement without a sound");
    same(play("a: <bd cp]", ""), "line 1.10: this ] should be a >", "wrong bracket");

    testOrder();
    testWords();

    printf("%d passed, %d failed\n", passed, failed);
    return failed > 0;
}
