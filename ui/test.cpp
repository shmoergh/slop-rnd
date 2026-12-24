// Checks the language and its patterns: make test
//
// Expected events are written as "start-end what", with times in bars.

#include "player.hpp"
#include "sample.hpp"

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
    player.hush();
    double worst = 0;                          // three notes at each of the moments
    for (size_t i = 0; i < times.size(); i++) worst = std::max(worst, std::fabs(times[i] - times[0] - double(i / 3) * 0.1));
    between(times.size(), 30, 36, "notes in a second");
    same(worst < 0.0005 ? "ok" : std::to_string(worst), "ok", "even timing");
    same(first.compare(0, 12, std::string("/dirt/play\0\0", 12)) == 0 ? "ok" : "no", "ok", "address");
    same(first.find(std::string("s\0\0\0" "909\0", 8)) != std::string::npos ? "ok" : "no", "ok", "909 is sent as a name");
    same(first.find("note") != std::string::npos ? "ok" : "no", "ok", "note is sent");
    std::vector<Light> lights = player.lights();
    same(lights.empty() ? "none" : lights[0].part + std::to_string(lights[0].run) + ":" + std::to_string(lights[0].from) + "-" + std::to_string(lights[0].to), "a7:3-6", "light");
    same(player.worst() < -0.05 ? "ok" : std::to_string(player.worst()), "ok", "sent ahead of time");
    close(in);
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
    same(wrong("synth a\n  swa .5").substr(0, 36), "2.3: I don't know the module swa. Th", "module");
    same(wrong("synth a\n  saw\n    res .5"), "3.5: saw has no res. It has: octave, tune, detune, into", "dial");
    same(wrong("synth a\n  saw 3"), "2.7: level goes from 0 to 1", "range");
    same(wrong("synth a\n  saw\n  lpf 900 follow env .5"), "3.18: there is no mover called env here. Add a line like: env", "no mover");
    same(wrong("synth a\n  saw\n    into lpf"), "3.10: there is no effect called lpf here", "no effect");
    same(wrong("synth a\n  lpf 900"), "1.1: this synth makes no sound yet. Add a line like: saw", "no source");
    same(wrong("synth a\n  saw\n  lpf 900 follow"), "3.11: follow needs a mover, like: follow env .5", "follow alone");
    same(wrong("synth a\n  saw\n"), "nothing", "a small synth is fine");
}

int main() {
    testPatches();
    testPlayer();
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
    same(play("a: bd\n  romo .2", ""), "line 2.3: I don't know the word romo. Did you mean room?", "misspelled word");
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

    printf("%d passed, %d failed\n", passed, failed);
    return failed > 0;
}
