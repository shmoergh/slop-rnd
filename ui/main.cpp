// slop2 UI: a live-coding editor drawn as an amber text grid on the framebuffer.
//
// It reads the code with language.hpp and plays it with player.hpp, takes keys
// from its terminal (a console, or SSH through tmux) and reads the touchscreen
// directly.
//
// Usage: ui SESSION_FILE [--chime]
//        ui --play FILE SECONDS     without a screen, for tests
//        ui --readahead LIST
//        ui --console     on the Pi's own console, see bench/07-ui.sh

#include "player.hpp"
#include "scanner.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

using std::string;
using Text = std::u32string;

static double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static bool exists(const char* path) { return access(path, F_OK) == 0; }

[[noreturn]] static void die(const string& message) {
    fprintf(stderr, "ui: %s: %s\n", message.c_str(), strerror(errno));
    exit(1);
}

// ---------------------------------------------------------------- UTF-8

static Text decode(const string& s) {
    Text out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        char32_t v = extra == 3 ? c & 7 : extra == 2 ? c & 15 : extra == 1 ? c & 31 : c;
        for (int k = 1; k <= extra && i + k < s.size(); k++) v = v << 6 | (s[i + k] & 63);
        out += v;
        i += extra + 1;
    }
    return out;
}

static string encode(const Text& s) {
    string out;
    for (char32_t c : s) {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) {
            out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63));
        } else {
            out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63));
            out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63));
        }
    }
    return out;
}

// ---------------------------------------------------------------- Screen

enum Glow : uint8_t { NONE, HELD, HIT };      // behind notes that are playing
static const uint32_t GLOW[] = {BACK, FAINT, 0x8C5800};

struct Cell {
    char32_t ch = U' ';
    uint8_t colour = AMBER;
    bool bold = false, inverse = false;
    uint8_t glow = NONE;
    bool operator==(const Cell& o) const {
        return ch == o.ch && colour == o.colour && bold == o.bold && inverse == o.inverse && glow == o.glow;
    }
};

struct Font {
    int width = 0, height = 0, stride = 0;
    std::unordered_map<char32_t, std::vector<uint8_t>> glyphs;

    explicit Font(const string& path) {
        FILE* pipe = popen(("zcat " + path).c_str(), "r");
        string data;
        char buffer[65536];
        size_t n;
        while (pipe && (n = fread(buffer, 1, sizeof buffer, pipe)) > 0) data.append(buffer, n);
        if (pipe) pclose(pipe);
        if (data.size() < 32) die("cannot read font " + path);
        uint32_t head[8];
        memcpy(head, data.data(), 32);
        uint32_t header = head[2], count = head[4], size = head[5];
        height = head[6];
        width = head[7];
        stride = (width + 7) / 8;
        size_t at = header + size_t(count) * size;
        for (uint32_t i = 0; i < count && at < data.size(); i++) {
            size_t end = data.find('\xff', at);
            if (end == string::npos) break;
            string chars = data.substr(at, end - at);
            chars = chars.substr(0, chars.find('\xfe'));
            auto* raw = reinterpret_cast<const uint8_t*>(data.data()) + header + size_t(i) * size;
            for (char32_t c : decode(chars)) glyphs[c].assign(raw, raw + size);
            at = end + 1;
        }
    }
};

class Screen {
public:
    int cols, rows, cw, ch, ox, oy;
    int scan = -1;                            // height of a bright line across the text, or -1

    Screen()
        : regular("/usr/share/consolefonts/Uni2-Terminus28x14.psf.gz"),
          bold("/usr/share/consolefonts/Uni2-TerminusBold28x14.psf.gz") {
        int fd = open("/dev/fb0", O_RDWR);
        if (fd < 0) die("/dev/fb0");
        fb_var_screeninfo var{};
        fb_fix_screeninfo fix{};
        ioctl(fd, FBIOGET_VSCREENINFO, &var);
        ioctl(fd, FBIOGET_FSCREENINFO, &fix);
        if (var.bits_per_pixel != 32) die("need a 32-bit screen");
        width = var.xres;
        height = var.yres;
        pitch = fix.line_length / 4;
        void* map = mmap(nullptr, size_t(fix.line_length) * height, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map == MAP_FAILED) die("mmap /dev/fb0");
        pixels = static_cast<uint32_t*>(map);
        cw = regular.width;
        ch = regular.height;
        cols = width / cw;
        rows = height / ch;
        ox = (width - cols * cw) / 2;
        oy = (height - rows * ch) / 2;
        cells.resize(cols * rows);
        shown.resize(cols * rows);
    }

    void clear() { std::fill(cells.begin(), cells.end(), Cell{}); }

    void put(int col, int row, char32_t c, Colour colour, bool isBold = false, bool inverse = false, Glow glow = NONE) {
        if (col < 0 || col >= cols || row < 0 || row >= rows) return;
        cells[row * cols + col] = {c, colour, isBold, inverse, glow};
    }

    void text(int col, int row, const Text& s, Colour colour, bool isBold = false) {
        for (char32_t c : s) put(col++, row, c, colour, isBold);
    }

    Cell& at(int col, int row) { return cells[row * cols + col]; }

    // Text on a canvas, at a pixel position.
    void text(Canvas& canvas, int x, int y, const Text& s, Colour colour, bool isBold = false) const {
        const Font& font = isBold ? bold : regular;
        for (char32_t c : s) {
            auto it = font.glyphs.find(c);
            if (it == font.glyphs.end()) it = font.glyphs.find(U'?');
            for (int j = 0; j < ch; j++)
                for (int i = 0; i < cw; i++)
                    if (it->second[j * font.stride + i / 8] >> (7 - i % 8) & 1) canvas.fill(x + i, y + j, 1, 1, PALETTE[colour]);
            x += cw;
        }
    }

    // Shows a canvas in place of the text from a row on, until uncover().
    // The screen's memory is slow, so only what changed goes there.
    void cover(const Canvas& canvas, int row) {
        coverFrom = row;
        coverTo = row + canvas.height / ch;
        const size_t w = size_t(canvas.width);
        const bool all = covered.size() != canvas.pixels.size() || now() - coveredAt > 2;
        if (all) { covered = canvas.pixels; coveredAt = now(); }
        for (int y = 0; y < canvas.height; y++) {
            const uint32_t* fresh = &canvas.pixels[size_t(y) * w];
            uint32_t* old = &covered[size_t(y) * w];
            size_t from = 0, to = w;
            if (!all) {
                if (memcmp(fresh, old, w * 4) == 0) continue;
                while (fresh[from] == old[from]) from++;
                while (fresh[to - 1] == old[to - 1]) to--;
                memcpy(old + from, fresh + from, (to - from) * 4);
            }
            memcpy(pixels + size_t(oy + row * ch + y) * pitch + ox + from, fresh + from, (to - from) * 4);
        }
    }

    void uncover() {
        covered.clear();
        for (int i = coverFrom * cols; i < coverTo * cols; i++) shown[i].ch = 0;
        coverFrom = coverTo = 0;
    }

    // Draws the cells that changed, or everything when asked to.
    void flush(bool all) {
        int scanRow = scan < 0 ? -1 : scan / ch;
        if (all) {
            for (int y = 0; y < height; y++)
                if (y < oy || y >= oy + rows * ch) std::fill_n(pixels + size_t(y) * pitch, width, BACK);
                else {
                    std::fill_n(pixels + size_t(y) * pitch, ox, BACK);
                    std::fill_n(pixels + size_t(y) * pitch + ox + cols * cw, width - ox - cols * cw, BACK);
                }
        }
        for (int i = 0; i < cols * rows; i++) {
            int row = i / cols;
            if (row >= coverFrom && row < coverTo) continue;
            if (!all && cells[i] == shown[i] && row != scanRow && row != shownScanRow) continue;
            draw(i % cols, row, cells[i]);
            shown[i] = cells[i];
        }
        shownScanRow = scanRow;
    }

private:
    void draw(int col, int row, const Cell& cell) {
        const Font& font = cell.bold ? bold : regular;
        auto it = font.glyphs.find(cell.ch);
        if (it == font.glyphs.end()) it = font.glyphs.find(U'?');
        uint32_t ink = PALETTE[cell.colour], paper = GLOW[cell.glow];
        if (cell.inverse) std::swap(ink, paper);
        for (int y = 0; y < ch; y++) {
            uint32_t* out = pixels + size_t(oy + row * ch + y) * pitch + ox + col * cw;
            if (row * ch + y == scan) { std::fill_n(out, cw, PALETTE[BRIGHT]); continue; }
            const uint8_t* line = it->second.data() + y * font.stride;
            for (int x = 0; x < cw; x++) out[x] = line[x / 8] >> (7 - x % 8) & 1 ? ink : paper;
        }
    }

    Font regular, bold;
    int width, height, pitch, coverFrom = 0, coverTo = 0, shownScanRow = -1;
    uint32_t* pixels;
    std::vector<uint32_t> covered;            // the canvas on the screen
    double coveredAt = 0;
    std::vector<Cell> cells, shown;
};

// ---------------------------------------------------------------- Knobs

struct Knob {
    const char32_t* label;
    std::vector<Text> names;   // the first is used for new code
    double low, high, preset;
    bool logarithmic;

    double toAmount(double v) const {
        double a = logarithmic ? std::log(std::max(v, low) / low) / std::log(high / low) : (v - low) / (high - low);
        return std::clamp(a, 0.0, 1.0);
    }
    double toValue(double a) const {
        return logarithmic ? low * std::pow(high / low, a) : low + a * (high - low);
    }
    Text format(double v) const {
        char s[32];
        if (high >= 100) snprintf(s, sizeof s, "%d", v < 100 ? int(std::lround(v)) : int(std::lround(v / 10)) * 10);
        else {
            snprintf(s, sizeof s, "%.2f", v);
            string t = s;
            while (t.back() == '0') t.pop_back();       // .5 and 1, not 0.50 and 1.00
            if (t.back() == '.') t.pop_back();
            if (t.size() > 1 && t[0] == '0') t.erase(0, 1);
            return decode(t);
        }
        return decode(s);
    }
};

static const std::vector<Knob> KNOBS = {
    {U"lpf", {U"lpf", U"cutoff"}, 50, 10000, 2000, true},
    {U"res", {U"res", U"resonance", U"lpq"}, 0, 0.5, 0, false},
    {U"room", {U"room"}, 0, 1, 0, false},
    {U"size", {U"size", U"roomsize"}, 0, 1, 0, false},
    {U"gain", {U"gain", U"volume", U"vol"}, 0, 1.5, 1, false},
    {U"pan", {U"pan"}, 0, 1, 0.5, false},
    {U"speed", {U"speed"}, 0.25, 4, 1, true},
    {U"delay", {U"delay"}, 0, 0.9, 0, false},
};

// Where a knob's value sits in the code.
struct Setting {
    bool present = false, number = false;
    int line = 0, from = 0, to = 0;
    double value = 0;
};

// ---------------------------------------------------------------- Editor

// One byte per character, so that columns are the same for the language.
static string plain(const Text& s) {
    string out;
    for (char32_t c : s) out += c < 0x7F ? char(c) : '\x7F';
    return out;
}

static std::vector<string> plainLines(const Text& code) {
    std::vector<string> out;
    for (size_t at = 0; at < code.size();) {
        size_t end = std::min(code.find(U'\n', at), code.size());
        out.push_back(plain(code.substr(at, end - at)));
        at = end + 1;
    }
    return out;
}

// The synths of SuperDirt. Every other sound is a folder of samples.
static const std::set<string> SYNTHS = {
    "super808", "superchip", "superclap", "supercomparator", "superfm", "superfork", "supergong", "supergrind",
    "superhammond", "superhat", "superhex", "superhoover", "superkick", "supermandolin", "supernoise", "superpiano",
    "superprimes", "superpwm", "superreese", "supersaw", "supersiren", "supersnare", "supersquare", "superstatic",
    "supertron", "supervibe", "superwavemechanics", "superzow", "cyclo", "gabor", "imp", "in", "inr", "pmsin", "psin",
    "soshats", "soskick", "sossnare", "sostoms"};

static bool soundExists(string name) {
    static const string folder = string(getenv("HOME")) + "/.local/share/SuperCollider/downloaded-quarks/Dirt-Samples/";
    return SYNTHS.count(name) || !exists(folder.c_str()) || exists((folder + name).c_str());
}

// How long a sample is, or 0.
static double sampleSeconds(const string& name, int n) {
    static std::map<string, double> known;
    const auto& files = sampleFiles(name);
    if (files.empty()) return 0;
    const string path = sampleFolder() + name + "/" + files[size_t(n) % files.size()];
    auto it = known.find(path);
    return it != known.end() ? it->second : known[path] = readWave(path, false).seconds;
}

static std::shared_ptr<const Patch> measured(Patch p) {
    for (const Module& m : p.modules)
        if (m.kind->word == "sample")
            if (double s = sampleSeconds(m.dials[0].choice, int(m.dials[1].value))) p.seconds[m.id] = s;
    return std::make_shared<const Patch>(p);
}

static bool blank(const Text& s) { return s.find_first_not_of(U" \t") == Text::npos; }

struct Block { int first, last; };   // inclusive line numbers

struct Message { std::vector<Text> lines; bool error; int line = -1; };   // line: of the block, or -1 for its end

static volatile sig_atomic_t quit = 0;

class App {
public:
    App(string sessionFile, bool playChime) : file(std::move(sessionFile)), chime(playChime) {
        load();
        openTouch();
        std::ifstream(loadTimesFile()) >> loader.expected;
        loader.expected = std::clamp(loader.expected, 1.0, 60.0);
        scsynth = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    }

    void run() {
        double lastFull = 0, lastPoll = 0;
        while (!quit) {
            drawn = now();
            draw();
            bool full = now() - lastFull > 2;   // repairs anything drawn over us
            screen.flush(full);
            if (lastFull == 0) stampFirstPicture();
            if (full) lastFull = now();
            if (touch < 0) openTouch();         // its driver may load after us

            pollfd fds[] = {{0, POLLIN, 0}, {touch, POLLIN, 0}, {scsynth, POLLIN, 0}, {player.newsFrom(), POLLIN, 0}};
            double until = now() + (dirtyKnob ? 0.03 : animating() ? 1 / 30.0 : now() < pressedUntil ? 0.08 : 0.25);
            for (int events = 1; events;) {         // news of notes to come needs no drawing yet
                double wait = std::max(std::min(until, nextLight()) - now(), 0.0);
                events = poll(fds, 4, int(std::ceil(wait * 1000)));
                if (events > 0 && fds[3].revents) { hearLights(); events--; }
                else if (events <= 0) break;
                if (events) break;
                events = now() < std::min(until, nextLight());
            }
            if (fds[0].revents & POLLIN) keys();
            else if (fds[0].revents & (POLLHUP | POLLERR)) break;
            if (fds[1].revents & POLLIN) touched();
            if (fds[2].revents & POLLIN) audioStatus();
            if (!started) checkLoading();
            if (now() - lastPoll > (audioRate ? 1 : 0.25)) {
                lastPoll = now();
                everySecond();
            }
            if (dirtyKnob && now() - lastKnobRun > 0.04) runKnob();
        }
        save();
    }

private:
    Screen screen;
    Player player;
    string file;
    bool chime;

    std::vector<Text> lines{U""};
    int line = 0, col = 0, scroll = 0;
    bool follow = true;                       // keep the cursor in view
    double changed = 0;                       // time of the last unsaved edit

    struct Snapshot { std::vector<Text> lines; int line, col; };
    std::vector<Snapshot> history;
    char lastEdit = 0;
    double lastEditTime = 0;

    int runs = 0;
    bool started = false;                     // the sound is up
    std::vector<Text> waiting;                // blocks run before that

    // The sound engine does not report progress while loading, so its bar follows
    // how long it took last time and only fills up when it is really done.
    struct { double expected = 6, begun = now(); bool done = false; } loader;

    struct Sent { string part; std::vector<Text> lines; };
    std::map<int, Sent> sent;                 // the code of recent runs
    std::vector<Light> lights;
    double drawn = 0;
    static constexpr double FLASH = 0.09;

    // The build-up at the start: a line sweeps down and leaves the code behind,
    // while a panel in place of the knobs draws waves as far as things have
    // loaded. The waves jump with the first notes, then the knobs take over.
    static constexpr double SWEEP = 0.8, FOLD = 0.25, KNOBS_IN = 0.7;
    double introSince = now(), panelSince = now(), knobsSince = 0, foldAt = 1e18, progress = 0;
    bool intro = true, panel = true;
    int chimeRun = 0, audioRate = 0;
    Canvas canvas;

    int pressed = -1;                         // the button to light up
    double pressedUntil = 0;
    std::map<Text, Message> messages;         // by the text of their block
    std::map<string, bool> playing;           // part -> muted
    double cpu = -1, cpuTime = -10;

    int scsynth = -1, touch = -1;
    int touchMaxX = 799, touchMaxY = 1279;
    struct { bool down = false, fresh = false, moved = false, ours = false; int x = 0, y = 0, x0 = 0, y0 = 0; } finger;
    int fingerScroll = 0, dragKnob = -1;
    double dragAmount = 0;
    bool dirtyKnob = false;
    double lastKnobRun = 0;

    static constexpr int LEFT = 2, CODE = 4, TOP = 4;
    int knobTop() const { return screen.rows - 11; }
    int codeBottom() const { return knobTop() - 2; }
    int buttonTop() const { return screen.rows - 3; }
    int codeWidth() const { return screen.cols - CODE - 2; }

    struct Visual { int line, from, to; int message; Text text; bool error; };   // line -1: a message row
    std::vector<Visual> layout;

    // ---- file

    void load() {
        std::ifstream in(file);
        std::vector<Text> read;
        string s;
        while (std::getline(in, s)) read.push_back(decode(s));
        if (read.empty())
            for (const char32_t* t : {U"tempo 120", U"", U"kick: bd*4", U"", U"hats: ~ hh ~ hh", U"  gain .8", U"",
                                      U"tune: arpy*8", U"  notes 0 .. 7", U"  scale c minor", U"  lpf sine 400 to 3000 over 4", U"  room .3"})
                read.push_back(t);
        lines = read;
    }

    void save() {
        if (!changed) return;
        string temporary = file + ".new";
        {
            std::ofstream out(temporary);
            for (const Text& l : lines) out << encode(l) << '\n';
            out.flush();
            if (!out) return;
        }
        int fd = open(temporary.c_str(), O_RDONLY);
        if (fd >= 0) { fsync(fd); close(fd); }
        if (rename(temporary.c_str(), file.c_str()) == 0) changed = 0;
    }

    // ---- blocks

    // A part is a line at the left edge with everything indented under it.
    bool blockAt(int at, Block& b) const {
        if (at < 0 || at >= int(lines.size()) || lines[at].empty()) return false;
        while (at > 0 && (blank(lines[at]) || lines[at][0] == U' ')) at--;
        if (blank(lines[at])) return false;
        b.first = b.last = at;
        for (int i = at + 1; i < int(lines.size()) && (blank(lines[i]) || lines[i][0] == U' '); i++)
            if (!blank(lines[i])) b.last = i;
        return true;
    }

    Text blockText(const Block& b) const {
        Text t;
        for (int i = b.first; i <= b.last; i++) t += lines[i] + U"\n";
        return t;
    }

    // The name of the part a block is, or nothing.
    static string partOf(const Text& t) { return Compiler::partName(plain(t.substr(0, t.find(U'\n')))); }

    // How far the lines right under a part's name are indented.
    size_t indentOf(const Block& b) const {
        for (int i = b.first + 1; i <= b.last; i++) if (!blank(lines[i])) return lines[i].find_first_not_of(U' ');
        return 2;
    }

    Setting find(const Block& b, const Knob& knob) const {
        const size_t indent = indentOf(b);
        for (int i = b.first + 1; i <= b.last; i++) {
            const Text l = lines[i].substr(0, Compiler::comment(plain(lines[i])));
            if (blank(l) || l.find_first_not_of(U' ') != indent) continue;
            size_t to = std::min(l.find(U' ', indent), l.size());
            if (std::find(knob.names.begin(), knob.names.end(), l.substr(indent, to - indent)) == knob.names.end()) continue;
            Setting s;
            s.present = true;
            s.line = i;
            size_t value = l.find_first_not_of(U' ', to), end = l.find_last_not_of(U' ') + 1;
            if (value == Text::npos) return s;
            Atom a(plain(l.substr(value, end - value)));
            s.number = a.numeric;
            s.value = a.number;
            s.from = int(value);
            s.to = int(end);
            return s;
        }
        return {};
    }

    // ---- running code

    // Reads a block and plays it. When something is wrong with it, what was
    // playing before goes on.
    void evaluate(const Text& t) {
        messages.erase(t);
        if (messages.size() > 200) messages.clear();
        Message m{{}, true};
        try {
            Program p = Compiler::compile(plainLines(t));
            if (p.tempo > 0) player.tempo(p.tempo);
            if (p.patch) {
                player.synth(measured(*p.patch));
                synths.insert(p.patch->name);
                for (const Module& s : p.patch->modules)
                    if (s.kind->word == "sample" && !soundExists(s.dials[0].choice)) m.lines.push_back(U"there is no sound called " + decode(s.dials[0].choice));
                if (!m.lines.empty()) messages[t] = m;
                return;
            }
            if (p.part.empty()) return;
            Block own;                        // synths it plays that were never run
            for (const string& s : p.sounds) if (!synths.count(s) && findSynth(s, own)) evaluate(blockText(own));
            keepSent(t, p.part, ++runs);
            player.play(p.part, p.pattern, runs);
            playing.emplace(p.part, false);
            Text missing;
            for (const string& s : p.sounds)
                if (!synths.count(s) && !soundExists(s)) missing += (missing.empty() ? U"" : U", ") + decode(s);
            if (!missing.empty()) m.lines.push_back(U"there is no sound called " + missing);
        } catch (const Mistake& e) {
            m.lines.push_back(decode(e.text));
            m.line = e.line;
        } catch (const TooMuch& e) {
            m.lines.push_back(decode(e.what()));
        }
        if (m.lines.empty()) return;
        messages[t] = m;
        Block b;
        if (blockAt(line, b) && blockText(b) == t) follow = true;
    }

    // Notes still to come can be from a slightly older version of the code.
    void keepSent(const Text& code, const string& part, int run) {
        int seen = 0;
        for (auto it = sent.end(); it != sent.begin();)
            if ((--it)->second.part == part && ++seen >= 12) it = sent.erase(it);
        Sent s{part, {}};
        for (size_t at = 0; at < code.size();) {
            size_t end = std::min(code.find(U'\n', at), code.size());
            s.lines.push_back(code.substr(at, end - at));
            at = end + 1;
        }
        sent[run] = s;
    }

    // Seconds since the kernel started, for the startup log.
    static void stampFirstPicture() {
        std::ifstream in("/proc/uptime");
        string uptime;
        in >> uptime;
        std::ofstream("/tmp/slop2-screen") << uptime << '\n';
    }

    static string loadTimesFile() { return string(getenv("HOME")) + "/logs/load-times"; }

    void checkLoading() {
        if (!exists("/tmp/superdirt-ready")) return;
        loader.done = true;
        loader.expected = now() - loader.begun;
        double uptime = 0;
        std::ifstream("/proc/uptime") >> uptime;
        if (uptime < 60)   // only a power-on is typical, later starts are much faster
            std::ofstream(loadTimesFile()) << loader.expected << '\n';
        begin();
    }

    void begin() {
        started = true;
        std::vector<Text> blocks;
        blocks.swap(waiting);
        foldAt = now() + 0.6;
        if (chime && blocks.empty()) {
            chimeRun = ++runs;
            player.play("chime", Compiler::compile({"chime: arpy:0 arpy:2 arpy:4", "  gain .9"}).pattern, chimeRun, true);
            foldAt = now() + 2.5;             // moved when the notes are known
        }
        Block b;                              // the tempo and the synths count from the start
        for (int i = 0; i < int(lines.size()); i++)
            if ((lines[i].compare(0, 5, U"tempo") == 0 || lines[i].compare(0, 6, U"synth ") == 0) && blockAt(i, b) && partOf(blockText(b)).empty())
                evaluate(blockText(b));
        for (const Text& t : blocks) evaluate(t);
        std::ofstream("/tmp/slop2-ready") << "ready\n";
    }

    void runBlock(int at) {
        Block b;
        if (!blockAt(at, b)) return;
        Text t = blockText(b);
        if (!started) {
            if (std::find(waiting.begin(), waiting.end(), t) == waiting.end()) waiting.push_back(t);
            messages[t] = {{U"runs when the sound is ready"}, false};
            return;
        }
        evaluate(t);
    }

    void toggle(int at) {
        Block b;
        if (!blockAt(at, b)) return;
        auto queued = std::find(waiting.begin(), waiting.end(), blockText(b));
        if (queued != waiting.end()) {
            messages.erase(*queued);
            waiting.erase(queued);
            return;
        }
        string part = partOf(blockText(b));
        auto it = playing.find(part);
        if (part.empty() || it == playing.end()) { runBlock(at); return; }
        it->second = !it->second;
        player.mute(part, it->second);
    }

    void hush() {
        dirtyKnob = false;
        for (const Text& t : waiting) messages.erase(t);
        waiting.clear();
        playing.clear();
        player.hush();
    }

    // ---- lights

    void hearLights() {
        for (const Light& light : player.lights()) {
            if (light.run == chimeRun && panel) foldAt = light.start + 0.4;
            if (lights.size() < 2000) lights.push_back(light);
            if (page == SOUND_PAGE && !draft.part.empty() && light.part == draft.part && hits.size() < 1000)
                hits.push_back({patch.name, light.start, light.end - light.start, 0, player.tempo() / 240});
        }
        for (const Hit& h : player.hits()) if ((h.synth == patch.name || (h.synth == "preview0" && !draft.part.empty())) && hits.size() < 1000) hits.push_back(h);
        for (auto& bad : player.troubles()) {
            playing.erase(bad.first);
            Block b;
            for (int i = 0; i < int(lines.size()); i++)
                if (blockAt(i, b) && b.first == i && partOf(lines[i]) == bad.first) messages[blockText(b)] = {{decode(bad.second)}, true};
        }
        double t = now();
        lights.erase(std::remove_if(lights.begin(), lights.end(), [&](const Light& l) { return l.end < t - 0.1; }), lights.end());
        hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.start + h.length < t - 2; }), hits.end());
    }

    static double flashEnd(const Light& l) { return l.start + std::min(FLASH, (l.end - l.start) / 2); }

    // When the picture next has to change.
    double nextLight() const {
        double next = 1e18;
        for (const Light& l : lights)
            for (double t : {l.start, flashEnd(l), l.end})
                if (t > drawn) next = std::min(next, t);
        if (page == SOUND_PAGE) for (const Hit& h : hits) if (h.start > drawn) next = std::min(next, h.start);
        return next;
    }

    // Finds a playing note in the code as it is now, which may have been edited
    // since it was run. Without a match there is no light.
    bool locate(const Light& l, int& at, int& shift) const {
        auto it = sent.find(l.run);
        if (it == sent.end() || l.line >= int(it->second.lines.size())) return false;
        const Text& old = it->second.lines[l.line];
        if (l.to > int(old.size()) || l.from >= l.to) return false;
        Block b;
        for (int first = 0; first < int(lines.size()); first = b.last + 1) {
            if (!blockAt(first, b) || b.last < first) { b.last = first; continue; }
            if (partOf(lines[first]) != it->second.part) continue;
            if (first + l.line <= b.last) {
                at = first + l.line;
                const Text& line = lines[at];
                shift = 0;
                if (line.compare(0, l.to, old, 0, l.to) == 0) return true;
                size_t rest = old.size() - l.from;                      // changed further left
                shift = int(line.size()) - int(old.size());
                if (line.size() >= rest && line.compare(line.size() - rest, rest, old, l.from, rest) == 0) return true;
            }
            shift = 0;
            for (at = first; at <= b.last; at++) if (lines[at] == old) return true;
        }
        return false;
    }

    // ---- editing

    void remember(char kind) {
        if (kind != lastEdit || kind == 'x' || now() - lastEditTime > 1.5) {
            history.push_back({lines, line, col});
            if (history.size() > 200) history.erase(history.begin());
        }
        lastEdit = kind;
        lastEditTime = now();
        changed = now();
        follow = true;
    }

    void insert(char32_t c) {
        remember('i');
        lines[line].insert(size_t(col++), 1, c);
    }

    void newline() {
        remember('x');
        Text rest = lines[line].substr(col);
        size_t indent = std::min(lines[line].find_first_not_of(U' '), lines[line].size());
        if (blank(lines[line])) {                                       // a second Enter leaves the part
            lines[line].clear();
            indent = col = 0;
        }
        indent = std::min(indent, size_t(col));
        lines[line].resize(col);
        string before = plain(lines[line]);
        if (blank(rest) && (!Compiler::partName(before).empty() || opens(before) || !synthOf(lines[line]).empty())) indent += 2;
        lines.insert(lines.begin() + line + 1, Text(indent, U' ') + rest);
        line++;
        col = int(indent);
    }

    // A line such as "every 4", which needs lines under it.
    static bool opens(const string& s) {
        size_t from = s.find_first_not_of(' ');
        return from != string::npos && BLOCKS.count(s.substr(from, s.find_first_of(" :", from) - from)) && s.find(": ") == string::npos;
    }

    void backspace() {
        if (col > 1 && col % 2 == 0 && blank(lines[line].substr(0, col))) {      // one step of indentation
            remember('b');
            lines[line].erase(size_t(col -= 2), 2);
        } else if (col > 0) {
            remember('b');
            lines[line].erase(size_t(--col), 1);
        } else if (line > 0) {
            remember('x');
            col = int(lines[line - 1].size());
            lines[line - 1] += lines[line];
            lines.erase(lines.begin() + line--);
        }
    }

    void undo() {
        if (history.empty()) return;
        lines = history.back().lines;
        line = history.back().line;
        col = history.back().col;
        history.pop_back();
        lastEdit = 0;
        changed = now();
        follow = true;
    }

    void move(int dl, int dc) {
        lastEdit = 0;
        follow = true;
        if (dc) {
            col += dc;
            if (col < 0 && line > 0) col = int(lines[--line].size());
            else if (col > int(lines[line].size()) && line + 1 < int(lines.size())) { line++; col = 0; }
        }
        line = std::clamp(line + dl, 0, int(lines.size()) - 1);
        col = std::clamp(col, 0, int(lines[line].size()));
    }

    // Nobody has to wait for an animation: any key or touch ends it.
    void skipAnimation() {
        intro = false;
        if (started && panel) foldAt = std::min(foldAt, now());
    }

    string keyBuffer;

    void keys() {
        char chunk[4096];
        ssize_t n = read(0, chunk, sizeof chunk);
        if (n <= 0) { quit = 1; return; }
        skipAnimation();
        keyBuffer.append(chunk, n);
        while (!keyBuffer.empty()) {
            size_t used = key(keyBuffer);
            if (!used) break;     // an incomplete sequence, wait for the rest
            keyBuffer.erase(0, used);
        }
    }

    size_t key(const string& s) {
        unsigned char c = s[0];
        if (c == 27) {
            if (s.size() == 1) {                                          // Escape alone
                if (picking) picking = 0;
                else closeSound();
                return 1;
            }
            if (s[1] == '\r') { press(0); return 2; }                     // Alt+Enter
            if (s[1] != '[' && s[1] != 'O') return 2;
            size_t i = 2;
            if (i < s.size() && s[i] == '[') i++;                         // Linux console F1-F5
            while (i < s.size() && (s[i] < '@' || s[i] > '~')) i++;
            if (i >= s.size()) return s.size() > 16 ? s.size() : 0;
            string seq = s.substr(2, i - 1);
            if (page == SOUND_PAGE) return i + 1;
            if (seq == "A") move(-1, 0);
            else if (seq == "B") move(1, 0);
            else if (seq == "C") move(0, 1);
            else if (seq == "D") move(0, -1);
            else if (seq == "H" || seq == "1~") { col = 0; move(0, 0); }
            else if (seq == "F" || seq == "4~") { col = int(lines[line].size()); move(0, 0); }
            else if (seq == "5~") move(-15, 0);
            else if (seq == "6~") move(15, 0);
            else if (seq == "3~") {
                int l = line, k = col;
                move(0, 1);
                if (l != line || k != col) backspace();
            }
            return i + 1;
        }
        switch (c) {
            case 5: press(0); return 1;                                   // Ctrl+E
            case 20: if (page == CODE_PAGE) press(1); return 1;           // Ctrl+T
            case 4: if (page == SOUND_PAGE) press(1); return 1;           // Ctrl+D
            case 15: turnPage(page == CODE_PAGE); return 1;               // Ctrl+O
            case 14: turnPage(page == SOUND_PAGE && scanning ? 0 : 2); return 1;   // Ctrl+N
            case 11: press(2); return 1;                                  // Ctrl+K
            case 26: press(3); return 1;                                  // Ctrl+Z
        }
        if (page == SOUND_PAGE) return 1;                                 // nothing to type into
        switch (c) {
            case '\r': case '\n': newline(); return 1;
            case 8: case 127: backspace(); return 1;
            case '\t': insert(U' '); insert(U' '); return 1;
        }
        if (c < 32) return 1;
        size_t length = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (s.size() < length) return 0;
        Text t = decode(s.substr(0, length));
        if (!t.empty()) insert(t[0]);
        return length;
    }

    // ---- touch

    void openTouch() {
        DIR* dir = opendir("/sys/class/input");
        while (dirent* e = dir ? readdir(dir) : nullptr) {
            string name = e->d_name;
            if (name.rfind("event", 0) != 0) continue;
            std::ifstream in("/sys/class/input/" + name + "/device/name");
            string device;
            std::getline(in, device);
            if (device.find("ouch") == string::npos) continue;
            touch = open(("/dev/input/" + name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            input_absinfo info{};
            if (ioctl(touch, EVIOCGABS(ABS_X), &info) == 0 && info.maximum > 0) {
                touchMaxX = info.maximum;
                finger.x = info.value * 800 / (touchMaxX + 1);     // only changes are reported
            }
            if (ioctl(touch, EVIOCGABS(ABS_Y), &info) == 0 && info.maximum > 0) {
                touchMaxY = info.maximum;
                finger.y = info.value * 1280 / (touchMaxY + 1);     // only changes are reported
            }
            break;
        }
        if (dir) closedir(dir);
    }

    void touched() {
        input_event events[64];
        ssize_t n;
        while ((n = read(touch, events, sizeof events)) > 0)
            for (size_t i = 0; i < n / sizeof(input_event); i++) {
                const input_event& e = events[i];
                if (e.type == EV_KEY && e.code == BTN_TOUCH) {
                    finger.down = e.value;
                    finger.fresh = e.value;
                } else if (e.type == EV_ABS && e.code == ABS_X) finger.x = e.value * 800 / (touchMaxX + 1);
                else if (e.type == EV_ABS && e.code == ABS_Y) finger.y = e.value * 1280 / (touchMaxY + 1);
                else if (e.type == EV_SYN && e.code == SYN_REPORT) fingerFrame();
            }
    }

    void fingerFrame() {
        int row = (finger.y - screen.oy) / screen.ch, column = (finger.x - screen.ox) / screen.cw;
        if (finger.down && finger.fresh) {
            skipAnimation();
            bool tab = row < BOARD && column >= 8 && column < 31;
            if (tab || (page == SOUND_PAGE && row >= buttonTop())) {
                finger.fresh = finger.ours = false;
                if (tab) turnPage(column < 15 ? 0 : column < 23 ? 1 : 2);
                else press(std::clamp((column - LEFT) / 14, 0, 3));
                return;
            }
        }
        if (page == SOUND_PAGE) {
            if (scanning) scanFinger(row, column);
            else soundFinger(row, column);
            return;
        }
        if (finger.down && finger.fresh) {
            finger.fresh = finger.moved = false;
            finger.ours = true;
            finger.x0 = finger.x;
            finger.y0 = finger.y;
            fingerScroll = scroll;
            dragKnob = -1;
            if (row >= buttonTop()) {           // act at once, not on release
                finger.ours = false;
                press(std::clamp((column - LEFT) / 14, 0, 3));
                return;
            }
            Block b;
            if (!panel && row > knobTop() && blockAt(line, b) && !partOf(blockText(b)).empty()) {
                int k = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0);
                Setting s = find(b, KNOBS[k]);
                if (!s.present || s.number) {
                    dragKnob = k;
                    dragAmount = KNOBS[k].toAmount(s.present ? s.value : KNOBS[k].preset);
                }
            }
        } else if (finger.down && finger.ours) {
            if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14 && !finger.moved) {
                finger.moved = true;
                if (dragKnob >= 0) { lastEdit = 0; remember('k'); }
            }
            if (!finger.moved) return;
            if (dragKnob >= 0) turn(dragKnob, dragAmount + (finger.x - finger.x0) / 400.0);
            else if ((finger.y0 - screen.oy) / screen.ch < codeBottom()) {
                scroll = std::max(0, fingerScroll + (finger.y0 - finger.y) / screen.ch);
                follow = false;
            }
        } else if (!finger.down && finger.ours) {
            finger.ours = false;
            Block b;
            if (!finger.moved && row >= knobTop() && blockAt(line, b) && !synthOf(lines[b.first]).empty()) wantSound = true;
            else if (!finger.moved && dragKnob < 0) tap(row, column);
            dragKnob = -1;
        }
    }

    void press(int button) {
        pressed = button;
        pressedUntil = now() + 0.15;
        if (page == SOUND_PAGE && button != 2) {
            if (button == 0) { if (scanning) tryOut(pieceFrom(), pieceTo()); else strike(); }
            else if (button == 1 && scanning) {
                Block b;
                if (findPart(playingPart(), b)) toggle(b.first);
                else say(U"no part plays this yet");
            } else if (button == 1) removeModule();
            else {
                const string name = patch.name;
                const Draft was = draft.part.empty() ? origin : draft;
                const bool open = !draft.part.empty();
                picking = 0;
                undo();
                std::vector<string> left = synthNames();
                Block b;
                if (open || !findSynth(name, b)) {            // back to what the part played before
                    Draft back = was;                         // it may have had another sample
                    if (findPart(was.part, b)) {
                        const std::vector<Draft> all = draftsOf(b);
                        if (!all.empty() && std::none_of(all.begin(), all.end(), [&](const Draft& d) { return d.sound == was.sound && d.n == was.n; })) back = all[0];
                        if (all.empty()) back = {};
                    } else back = {};
                    if (!back.part.empty() && showDraft(back)) {
                        if (playing.count(was.part) && findPart(was.part, b)) evaluate(blockText(b));
                    } else {
                        patch = Patch{};
                        draft = {};
                        if (!left.empty()) showSynth(left[0]);
                    }
                } else showSynth(name);
                if (page == SOUND_PAGE && draft.part.empty()) runSynth();
            }
            return;
        }
        if (button == 0) runBlock(line);
        else if (button == 1) toggle(line);
        else if (button == 2) hush();
        else undo();
    }

    // 0: the code, 1: the sound, 2: the scanner
    void turnPage(int to) {
        scanning = to == 2;
        picking = 0;
        if (to && page == CODE_PAGE) wantSound = true;        // see draw()
        else if (to == 2) lookAtModule();
        else if (!to) { wantSound = false; closeSound(); }
    }

    void tap(int row, int column) {
        int i = row - TOP + scroll;
        if (row < TOP || row >= codeBottom() || layout.empty()) return;
        const Visual& v = layout[std::clamp(i, 0, int(layout.size()) - 1)];
        if (v.line < 0) return;
        if (column < CODE) { toggle(v.line); return; }
        line = v.line;
        col = std::clamp(v.from + column - CODE, 0, int(lines[line].size()));
        lastEdit = 0;
    }

    // Writes a knob's value into the code, and plays it if the part is on.
    void turn(int k, double amount) {
        Block b;
        if (!blockAt(line, b)) return;
        const Knob& knob = KNOBS[k];
        Text value = knob.format(knob.toValue(std::clamp(amount, 0.0, 1.0)));
        Setting s = find(b, knob);
        if (s.number) {
            if (lines[s.line].substr(s.from, s.to - s.from) == value) return;
            lines[s.line].replace(s.from, s.to - s.from, value);
            if (line == s.line && col > s.from) col = s.from + int(value.size());
        } else if (!s.present) {
            lines.insert(lines.begin() + b.last + 1, Text(indentOf(b), U' ') + knob.names[0] + U" " + value);
        }
        changed = now();
        if (playing.count(partOf(blockText(b)))) dirtyKnob = true;
    }

    void runKnob() {
        dirtyKnob = false;
        lastKnobRun = now();
        if (page == SOUND_PAGE) runSynth();
        else runBlock(line);
    }

    // ---- once a second

    void everySecond() {
        if (changed && now() - changed > 1) save();
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(57110);
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sendto(scsynth, "/status\0,\0\0\0", 12, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
    }

    // "/status.reply" ,iiiiiffdd: the first float is the average CPU load.
    void audioStatus() {
        uint8_t p[256];
        ssize_t n;
        while ((n = recv(scsynth, p, sizeof p, 0)) > 0) {
            if (n < 52 || memcmp(p, "/status.reply", 13) != 0) continue;
            size_t at = 16;
            at += (strnlen(reinterpret_cast<char*>(p) + at, 32) + 4) & ~size_t(3);
            at += 5 * 4;
            if (at + 4 > size_t(n)) continue;
            uint32_t raw;
            memcpy(&raw, p + at, 4);
            raw = ntohl(raw);
            float load;
            memcpy(&load, &raw, 4);
            cpu = load;
            cpuTime = now();
            uint64_t bits = 0;                                  // the first double: the sample rate
            for (size_t i = at + 8; i < at + 16 && i < size_t(n); i++) bits = bits << 8 | p[i];
            double rate;
            memcpy(&rate, &bits, 8);
            if (rate > 1000 && rate < 1e6) audioRate = int(rate);
        }
    }

    // ---- the sound page: one synth as modules and wires

    enum Page { CODE_PAGE, SOUND_PAGE } page = CODE_PAGE;
    bool wantSound = false;                   // open it when the start is over
    Patch patch;                              // the synth on the page, empty without one
    string selected;                          // a module of it
    Schematic schematic;
    Canvas board;
    std::vector<Hit> hits;                    // its notes
    std::set<string> synths;                  // known to the sound engine
    int picking = 0;                          // choosing a module to add, on this page of them
    // The sound of a part that is not made of modules yet. It is shown as if it
    // were, and only the first change writes it into the code.
    struct Draft { string part, sound, n; };
    Draft draft, origin;                      // origin: what the patch was before that
    string alsoRun;                           // a part to run with the synth
    int knobPage = 0, dragSlot = -1;
    string dragFrom;                          // a wire being pulled from here
    Text hint;
    double hintUntil = 0;

    static constexpr int BOARD = 3, BOARD_ROWS = 28;
    int nameRow() const { return BOARD + BOARD_ROWS; }

    void say(const Text& t) { hint = t; hintUntil = now() + 4; }

    // The name of the synth a block is, or nothing.
    static string synthOf(const Text& t) {
        std::istringstream in(plain(t.substr(0, t.find(U'\n'))));
        string word, name;
        in >> word >> name;
        return word == "synth" && t[0] == U's' && name[0] != '#' ? name : "";
    }

    std::vector<string> synthNames() const {
        std::vector<string> all;
        for (const Text& l : lines) {
            string name = l.empty() ? "" : synthOf(l);
            if (!name.empty() && std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name);
        }
        return all;
    }

    bool findSynth(const string& name, Block& b) const {
        for (int i = 0; i < int(lines.size()); i++)
            if (!lines[i].empty() && !name.empty() && synthOf(lines[i]) == name) return blockAt(i, b);
        return false;
    }

    // Shows a synth. When its code has a mistake, that is shown instead.
    bool showSynth(const string& name) {
        Block b;
        if (!findSynth(name, b)) return false;
        try {
            Patch read = Patch::read(plainLines(blockText(b)));
            if (read.name != patch.name) { hits.clear(); selected.clear(); knobPage = 0; }
            patch = read;
            draft = {};
        } catch (const Mistake& m) {
            line = b.first;
            col = 0;
            lastEdit = 0;
            evaluate(blockText(b));
            follow = true;
            closeSound();
            return false;
        }
        if (!patch.find(selected)) { selected = patch.modules[0].id; knobPage = 0; }
        if (scanning) lookAtModule();
        return true;
    }

    // ---- sounds that are not made of modules yet

    // Where the sounds of a part are written: line, and from where to where.
    struct SoundText { int line; size_t from, to; };
    std::vector<SoundText> soundTexts(const Block& b) const {
        std::vector<SoundText> all;
        for (int i = b.first; i <= b.last; i++) {
            const string l = plain(lines[i]);
            const size_t end = Compiler::comment(l), from = l.find_first_not_of(' ');
            if (from == string::npos || from >= end) continue;
            const size_t colon = l.find(':');
            if (i == b.first) { if (colon < end) all.push_back({i, colon + 1, end}); continue; }
            if (l.compare(from, 6, "sound ") == 0) all.push_back({i, from + 6, end});
            const size_t inner = l.find(": sound ");
            if (inner < end) all.push_back({i, inner + 8, end});
        }
        return all;
    }

    // The sounds in such a place, each as from, to, name and sample number.
    struct Word { size_t from, to; string sound, n; };
    static std::vector<Word> soundWords(const string& l, size_t from, size_t to) {
        std::vector<Word> all;
        for (size_t i = from; i < to;) {
            if (!isalnum(static_cast<unsigned char>(l[i]))) { i++; continue; }
            Word w{i, i, "", ""};
            while (w.to < to && (isalnum(static_cast<unsigned char>(l[w.to])) || l[w.to] == '_')) w.to++;
            w.sound = l.substr(i, w.to - i);
            const bool number = w.sound.find_first_not_of("0123456789") == string::npos;
            if (w.to + 1 < to && l[w.to] == ':' && isdigit(static_cast<unsigned char>(l[w.to + 1]))) {
                size_t end = w.to + 1;
                while (end < to && isdigit(static_cast<unsigned char>(l[end]))) end++;
                w.n = l.substr(w.to + 1, end - w.to - 1);
                w.to = end;
            }
            if (!(number && i > from && strchr("*/!@?(%,.", l[i - 1]))) all.push_back(w);
            i = w.to;
        }
        return all;
    }

    std::vector<Draft> draftsOf(const Block& b) const {
        std::vector<Draft> all;
        const string part = partOf(lines[b.first]);
        if (part.empty()) return all;
        Block own;
        for (const SoundText& s : soundTexts(b))
            for (const Word& w : soundWords(plain(lines[s.line]), s.from, s.to)) {
                bool there = !soundExists(w.sound) || findSynth(w.sound, own);
                for (const Draft& d : all) there = there || (d.sound == w.sound && d.n == w.n);
                if (!there) all.push_back({part, w.sound, w.n});
            }
        return all;
    }

    std::vector<Draft> drafts() const {
        std::vector<Draft> all;
        Block b{0, -1};
        for (int i = 0; i < int(lines.size()); i = std::max(b.last, i) + 1)
            if (!blank(lines[i]) && lines[i][0] != U' ' && blockAt(i, b) && b.first == i)
                for (const Draft& d : draftsOf(b)) all.push_back(d);
        return all;
    }

    bool findPart(const string& part, Block& b) const {
        for (int i = 0; i < int(lines.size()); i++)
            if (!part.empty() && !lines[i].empty() && lines[i][0] != U' ' && partOf(lines[i]) == part) return blockAt(i, b);
        return false;
    }

    // What a line under a part's name sets to one plain number, or nothing.
    bool plainSetting(int i, size_t indent, string& control, double& number) const {
        const string l = plain(lines[i]).substr(0, Compiler::comment(plain(lines[i])));
        std::istringstream in(l);
        string word, value, more;
        in >> word >> value >> more;
        const Atom a(value.empty() ? "?" : value);
        auto known = CONTROLS.find(word);
        if (l.find_first_not_of(' ') != indent || !more.empty() || !a.numeric || known == CONTROLS.end()) return false;
        control = known->second.name;
        number = a.number;
        return true;
    }

    // Filters and spaces that a part sets go into its sound, to be turned there.
    std::vector<int> movedLines(const Block& b, std::map<string, double>& values) const {
        static const std::set<string> WHAT = {"cutoff", "resonance", "hcutoff", "room", "size", "delay", "delaytime", "delayfeedback"};
        std::map<string, std::vector<int>> at;
        std::set<string> twice;
        const size_t indent = indentOf(b);
        for (int i = b.first + 1; i <= b.last; i++) {
            string control;
            double v;
            std::istringstream in(plain(lines[i]));
            string word;
            in >> word;
            auto any = CONTROLS.find(word);
            if (any == CONTROLS.end() || !WHAT.count(any->second.name)) continue;
            if (plainSetting(i, indent, control, v) && !at.count(control)) { at[control].push_back(i); values[control] = v; }
            else twice.insert(any->second.name);        // set in some other way too, so it stays
        }
        auto needs = [&](const char* first, std::initializer_list<const char*> with) {
            bool fine = at.count(first) && !twice.count(first);
            for (const char* w : with) fine = fine && !twice.count(w);
            for (const Kind& k : kinds()) for (const Dial& d : k.dials)
                if (!k.ready && fine && !d.control.empty() && values.count(d.control) && (d.control == first || std::find_if(with.begin(), with.end(), [&](const char* w) { return d.control == w; }) != with.end()))
                    fine = values[d.control] >= d.low && values[d.control] <= d.high;
            if (fine) return;
            values.erase(first);
            at.erase(first);
            for (const char* w : with) { values.erase(w); at.erase(w); }
        };
        needs("cutoff", {"resonance"});
        needs("hcutoff", {});
        needs("room", {"size"});
        needs("delay", {"delaytime", "delayfeedback"});
        std::vector<int> all;
        for (auto& a : at) all.insert(all.end(), a.second.begin(), a.second.end());
        std::sort(all.begin(), all.end());
        return all;
    }

    string freeName(string wanted) const {
        string name;
        for (char c : wanted) if (isalnum(static_cast<unsigned char>(c))) name += char(tolower(c));
        if (name.empty() || isdigit(static_cast<unsigned char>(name[0]))) name = "own" + name;
        name.resize(std::min<size_t>(name.size(), 17));
        std::set<string> taken;
        for (const string& s : synthNames()) taken.insert(s);
        for (const Draft& d : drafts()) taken.insert(d.sound);     // it would replace those samples
        if (!taken.count(name)) return name;
        for (int i = 2;; i++) if (!taken.count(name + std::to_string(i))) return name + std::to_string(i);
    }

    // Shows what a part plays as modules that sound the same.
    bool showDraft(const Draft& d) {
        Block b;
        if (!findPart(d.part, b)) return false;
        for (int i = b.first + 1; i <= b.last; i++) {
            std::istringstream in(plain(lines[i]));
            string word;
            in >> word;
            if (word == "n" || word == "loopat" || word == "unit") {
                say(decode(d.part) + U" uses " + decode(word) + U", which modules can't do yet");
                return false;
            }
        }
        const bool synth = SYNTHS.count(d.sound);
        if (synth && !kindOf(d.sound)) { say(decode(d.sound) + U" can't be opened yet"); return false; }
        std::map<string, double> v;
        movedLines(b, v);
        auto set = [&](const char* word, const char* control) { return v.count(control) ? "    " + string(word) + " " + writeNumber(v[control]) : ""; };
        std::vector<string> code{"synth " + freeName(draftsOf(b).size() > 1 ? d.part + d.sound + d.n : d.part), (synth ? "  " : "  sample ") + d.sound + (synth ? " 1" : "")};
        if (!synth && !d.n.empty()) code.push_back("    n " + d.n);
        if (!synth) code.push_back("    level 1");
        if (synth && v.count("resonance"))                     // it goes to the synth itself too
            for (const Dial& dial : kindOf(d.sound)->dials) if (dial.control == "resonance") code.push_back(set("resonance", "resonance"));
        if (v.count("hcutoff")) { code.push_back("  hpf " + writeNumber(v["hcutoff"])); code.push_back("    res 0"); }
        if (v.count("cutoff")) {
            code.push_back("  lpf " + writeNumber(v["cutoff"]));
            code.push_back("    res " + writeNumber(v.count("resonance") ? v["resonance"] : 0));
            code.push_back("    slope soft");
        }
        if (v.count("room")) { code.push_back("  room " + writeNumber(v["room"])); code.push_back(set("size", "size")); }
        if (v.count("delay")) {
            code.push_back("  delay " + writeNumber(v["delay"]));
            code.push_back(set("time", "delaytime"));
            code.push_back(set("feedback", "delayfeedback"));
        }
        for (const char* l : {"  out .75", "    decay .005", "    sustain 1", "    release .005"}) code.push_back(l);
        try { patch = Patch::read(code); }
        catch (const Mistake& m) { say(decode(m.text)); return false; }
        draft = d;
        origin = {};
        hits.clear();
        selected = patch.modules[0].id;
        knobPage = 0;
        if (scanning) lookAtModule();
        return true;
    }

    // Writes it into the code above its part, which then plays it.
    void keepDraft() {
        Block b;
        const Draft d = draft;
        draft = {};
        if (!findPart(d.part, b)) return;
        for (const SoundText& s : soundTexts(b)) {
            const std::vector<Word> words = soundWords(plain(lines[s.line]), s.from, s.to);
            for (size_t i = words.size(); i-- > 0;)
                if (words[i].sound == d.sound && words[i].n == d.n) lines[s.line].replace(words[i].from, words[i].to - words[i].from, decode(patch.name));
        }
        std::map<string, double> values;
        const std::vector<int> moved = movedLines(b, values);
        for (size_t i = moved.size(); i-- > 0;) {
            lines.erase(lines.begin() + moved[i]);
            if (line >= moved[i] && line > 0) line--;
        }
        lines.insert(lines.begin() + b.first, 2, Text());
        lines[b.first] = U"synth " + decode(patch.name);
        if (line >= b.first) line += 2;
        col = std::clamp(col, 0, int(lines[line].size()));
        origin = d;
        if (playing.count(d.part)) alsoRun = d.part;
        say(U"now yours: synth " + decode(patch.name) + U", played by " + decode(d.part));
    }

    // Says so when a part has its own idea of a knob that is being turned.
    void warnOfPart(const Dial& d) {
        if (d.control.empty() || !draft.part.empty()) return;
        Block b{0, -1};
        for (int i = 0; i < int(lines.size()); i = std::max(b.last, i) + 1) {
            if (blank(lines[i]) || lines[i][0] == U' ' || !blockAt(i, b) || b.first != i) continue;
            bool plays = false;
            for (const SoundText& s : soundTexts(b)) for (const Word& w : soundWords(plain(lines[s.line]), s.from, s.to)) plays = plays || w.sound == patch.name;
            for (int k = b.first + 1; plays && k <= b.last; k++) {
                std::istringstream in(plain(lines[k]));
                string word;
                in >> word;
                auto known = CONTROLS.find(word);
                if (known != CONTROLS.end() && known->second.name == d.control) {
                    say(U"the part " + decode(partOf(lines[b.first])) + U" has its own " + decode(word) + U", that one counts");
                    return;
                }
            }
        }
    }

    // Opens the synth at the cursor, or the one that the part there plays.
    void openSound() {
        wantSound = false;
        if (dirtyKnob) runKnob();
        page = SOUND_PAGE;
        picking = 0;
        hintUntil = 0;
        Block b;
        string name;
        std::vector<Draft> here;
        if (blockAt(line, b)) {
            name = synthOf(lines[b.first]);
            if (name.empty())
                try {
                    here = draftsOf(b);
                    Block own;
                    for (const string& s : Compiler::compile(plainLines(blockText(b))).sounds) if (findSynth(s, own)) { name = s; break; }
                } catch (const Mistake&) {}
        }
        if (name.empty() && !here.empty() && showDraft(here[0])) return;
        std::vector<string> all = synthNames();
        if (name.empty() && std::find(all.begin(), all.end(), patch.name) != all.end()) name = patch.name;
        if (name.empty() && !all.empty()) name = all[0];
        if (!name.empty()) { showSynth(name); return; }
        patch = Patch{};
        draft = {};
        for (const Draft& d : drafts()) if (showDraft(d)) break;
        if (scanning) lookAtModule();
    }

    void closeSound() {
        if (page == CODE_PAGE) return;
        if (dirtyKnob) runKnob();
        page = CODE_PAGE;
        dragFrom.clear();
        dragSlot = -1;
        Block b, here;                         // the cursor goes to the synth, unless a part that plays it is there
        if (findSynth(patch.name, b) && blockAt(line, here) && !synthOf(lines[here.first]).empty() && here.first != b.first) { line = b.first; col = 0; }
        follow = true;
        screen.uncover();
    }

    // Puts the synth back into the code.
    void writeSynth() {
        if (!draft.part.empty()) keepDraft();
        Block b;
        if (!findSynth(patch.name, b)) return;
        std::vector<Text> code;
        for (const string& s : patch.write()) code.push_back(decode(s));
        lines.erase(lines.begin() + b.first, lines.begin() + b.last + 1);
        lines.insert(lines.begin() + b.first, code.begin(), code.end());
        if (line > b.last) line += int(code.size()) - (b.last - b.first + 1);
        else if (line > b.first) line = std::min(line, b.first + int(code.size()) - 1);
        col = std::clamp(col, 0, int(lines[line].size()));
        changed = now();
        dirtyKnob = true;
    }

    void runSynth() {
        Block b;
        if (started && findSynth(patch.name, b)) evaluate(blockText(b));
        if (!alsoRun.empty() && findPart(alsoRun, b)) evaluate(blockText(b));
        alsoRun.clear();
    }

    void changePatch() {                       // after remember()
        writeSynth();
        runKnob();
        if (quiet()) strike();
    }

    void newSynth() {
        static const char* NAMES[] = {"hauler", "beacon", "orbit", "reactor", "airlock", "signal", "colony", "derelict", "cryo", "ion", "probe", "vapour"};
        std::vector<string> all = synthNames();
        string name;
        for (int i = 0; name.empty(); i++) {
            string n = NAMES[i % 12] + (i < 12 ? "" : std::to_string(i / 12 + 1));
            if (std::find(all.begin(), all.end(), n) == all.end()) name = n;
        }
        remember('x');
        int at = 0;                            // after the other synths, or the tempo
        Block b;
        if (!all.empty() && findSynth(all.back(), b)) at = b.last + 1;
        else for (int i = 0; i < int(lines.size()) && !at; i++) if (lines[i].compare(0, 6, U"tempo ") == 0) at = i + 1;
        std::vector<Text> code;
        if (at) code.push_back(U"");
        code.push_back(U"synth " + decode(name));
        for (const char32_t* t : {U"  saw .8", U"  lpf 700 follow env .4", U"    res .2", U"  env", U"    decay .3", U"  out .8"}) code.push_back(t);
        if (at >= int(lines.size()) || !blank(lines[at])) code.push_back(U"");
        lines.insert(lines.begin() + at, code.begin(), code.end());
        if (line >= at) line += int(code.size());
        showSynth(name);
        runSynth();
        strike();
        say(U"use it in a part: sound " + decode(name));
    }

    void strike() {
        if (!started) { say(U"the sound is still starting"); return; }
        if (patch.name.empty()) return;
        bool sampled = false;                  // samples sound as recorded at middle c
        for (const Module& m : patch.modules) sampled = sampled || m.kind->word == "sample";
        Patch heard = patch;
        if (!draft.part.empty()) heard.name = "preview0";      // not known by its name yet
        player.synth(measured(heard));
        for (const Module& m : patch.modules) if (m.kind->ready && m.dials.size() > 2 && m.kind->dials.back().word != "tune") sampled = true;
        player.strike(heard.name, sampled ? 60 : 48, 0.4);
    }

    bool quiet() const {
        for (const Hit& h : hits) if (h.start + h.length > now() - 1) return false;
        return true;
    }

    Live live() const {
        Live l;
        for (const Hit& h : hits)
            if (h.start <= drawn && drawn - h.start < l.age) l = {drawn - h.start, h.length, h.cycle + (drawn - h.start) * h.speed, h.speed};
        return l;
    }

    void removeModule() {
        const Module* m = patch.find(selected);
        if (!m || picking) return;
        int sources = 0;
        for (const Module& other : patch.modules) sources += other.is(Kind::SOURCE);
        if (m->is(Kind::OUT)) { say(U"a sound always has an out"); return; }
        if (m->is(Kind::SOURCE) && sources == 1) { say(U"a sound needs something to start from"); return; }
        remember('x');
        size_t at = size_t(m - &patch.modules[0]);
        patch.remove(selected);
        selected = patch.modules[std::min(at, patch.modules.size() - 1)].id;
        knobPage = 0;
        changePatch();
    }

    // Joins two modules with a wire, or cuts the one between them.
    void join(const string& from, const string& to, int dial = -1) {
        const Module *a = patch.find(from), *b = patch.find(to);
        if (!a || !b || a == b) return;
        if (b->is(Kind::MOVER) && !a->is(Kind::MOVER)) std::swap(a, b);
        const string source = a->id, target = b->id;
        if (a->is(Kind::MOVER)) {
            const size_t d = dial < 0 ? Patch::mainDial(*b) : size_t(dial);
            if (!Patch::canFollow(*b, d)) { say(decode(dial < 0 ? target : b->kind->dials[d].word) + U" can't follow anything"); return; }
            std::vector<Follow>& follows = patch.find(target)->dials[d].follows;
            auto old = std::find_if(follows.begin(), follows.end(), [&](const Follow& f) { return f.mover == source; });
            if (old == follows.end() && follows.size() >= 3) { say(U"a knob can follow 3 movers"); return; }
            remember('x');
            if (old != follows.end()) { follows.erase(old); say(U"cut"); }
            else { patch.follow(source, target, d); say(U"joined. drag it there again to cut it"); }
        } else if (a->is(Kind::SOURCE) && (b->is(Kind::EFFECT) || b->is(Kind::OUT))) {
            remember('x');
            patch.find(source)->into.clear();
            if (patch.goesInto(*a) != target) patch.find(source)->into = target;
        } else if (a->is(Kind::EFFECT) && b->is(Kind::EFFECT)) {
            remember('x');
            const Kind* kind = a->kind;
            size_t place = size_t(b - &patch.modules[0]);
            patch.moveBefore(source, target);
            selected = patch.modules[place].kind == kind ? patch.modules[place].id : target;
            knobPage = 0;
            changePatch();
            return;
        } else { say(U"these two can't be joined"); return; }
        if (selected != target) knobPage = 0;
        selected = target;
        changePatch();
    }

    // ---- its knobs

    struct Slot { size_t dial; int follow; };  // follow: which of the dial's wires, or -1 for the dial

    std::vector<Slot> slots() const {
        std::vector<Slot> all;
        if (const Module* m = patch.find(selected))
            for (size_t i = 0; i < m->dials.size(); i++) {
                all.push_back({i, -1});
                for (size_t f = 0; f < m->dials[i].follows.size(); f++) all.push_back({i, int(f)});
            }
        return all;
    }

    // The knob at a place on the screen, or -1.
    int slotAt(int row, int column) const {
        if (row <= knobTop() || row >= buttonTop()) return -1;
        int k = std::clamp((column - LEFT) / 14, 0, 3) + (row >= knobTop() + 5 ? 4 : 0) + knobPage * 8;
        return k < int(slots().size()) ? k : -1;
    }

    static const std::vector<string>& sampleNames() {
        static const std::vector<string> all = [] {
            std::vector<string> names;
            DIR* dir = opendir((string(getenv("HOME")) + "/.local/share/SuperCollider/downloaded-quarks/Dirt-Samples").c_str());
            while (dirent* e = dir ? readdir(dir) : nullptr)
                if (e->d_type == DT_DIR && e->d_name[0] != '.' && string(e->d_name).find(' ') == string::npos) names.push_back(e->d_name);
            if (dir) closedir(dir);
            std::sort(names.begin(), names.end());
            return names;
        }();
        return all;
    }

    static const std::vector<string>& choicesOf(const Dial& d) { return d.choices.empty() ? sampleNames() : d.choices; }

    double slotAmount(const Slot& s) const {
        const Module& m = *patch.find(selected);
        const Dial& d = m.kind->dials[s.dial];
        const Position& p = m.dials[s.dial];
        if (s.follow >= 0) return (p.follows[size_t(s.follow)].amount + 1) / 2;
        if (d.curve != Dial::CHOICE) return d.toAmount(p.value);
        const auto& all = choicesOf(d);
        size_t at = size_t(std::find(all.begin(), all.end(), p.choice) - all.begin());
        return all.size() < 2 || at == all.size() ? 0 : double(at) / double(all.size() - 1);
    }

    void turnSlot(const Slot& s, double amount) {
        Module& m = *patch.find(selected);
        const Dial& d = m.kind->dials[s.dial];
        Position& p = m.dials[s.dial];
        const string before = joinLines(patch.write());
        amount = std::clamp(amount, 0.0, 1.0);
        if (s.follow >= 0) p.follows[size_t(s.follow)].amount = std::round((amount * 2 - 1) * 50) / 50;
        else if (d.curve == Dial::CHOICE) {
            const auto& all = choicesOf(d);
            if (all.empty()) return;
            p.choice = all[size_t(std::lround(amount * double(all.size() - 1)))];
        } else {
            double v = d.toValue(amount);
            if (d.word == "lfo") v = std::pow(2, std::round(std::log2(v)));     // in step with the bars
            if (d.curve == Dial::LINEAR) v = std::round(v * 100) / 100;
            if (v >= 1000) v = std::round(v / 10) * 10;
            p.value = std::clamp(atof(writeNumber(v).c_str()), d.low, d.high);
        }
        if (joinLines(patch.write()) != before) writeSynth();
    }

    static string joinLines(const std::vector<string>& all) {
        string s;
        for (const string& l : all) s += l + "\n";
        return s;
    }

    // ---- touching it

    int boardX() const { return finger.x - screen.ox; }
    int boardY() const { return finger.y - screen.oy - BOARD * screen.ch; }

    void soundFinger(int row, int column) {
        if (finger.down && finger.fresh) {
            finger.fresh = finger.moved = false;
            finger.ours = true;
            finger.x0 = finger.x;
            finger.y0 = finger.y;
            dragSlot = -1;
            dragFrom.clear();
            if (patch.name.empty()) return;
            if (row >= BOARD && row < nameRow() && !picking) {
                dragFrom = schematic.at(boardX(), boardY());
                if (dragFrom == "+") dragFrom.clear();
            }
            dragSlot = slotAt(row, column);
            if (dragSlot >= 0) dragAmount = slotAmount(slots()[size_t(dragSlot)]);
        } else if (finger.down && finger.ours) {
            if (std::abs(finger.x - finger.x0) + std::abs(finger.y - finger.y0) > 14 && !finger.moved) {
                finger.moved = true;
                if (dragSlot >= 0) {
                    lastEdit = 0;
                    remember('k');
                    const Slot s = slots()[size_t(dragSlot)];
                    if (s.follow < 0) warnOfPart(patch.find(selected)->kind->dials[s.dial]);
                }
            }
            if (finger.moved && dragSlot >= 0) turnSlot(slots()[size_t(dragSlot)], dragAmount + (finger.x - finger.x0) / 400.0);
        } else if (!finger.down && finger.ours) {
            finger.ours = false;
            const string from = dragFrom;
            const int slot = dragSlot;
            dragFrom.clear();
            dragSlot = -1;
            if (!finger.moved) { soundTap(row, column, slot); return; }
            if (slot >= 0) {
                if (dirtyKnob) runKnob();
                if (quiet()) strike();
            } else if (!from.empty()) {
                int over = slotAt(row, column);
                const Module* m = patch.find(from);
                if (over >= 0 && m->is(Kind::MOVER)) join(from, selected, int(slots()[size_t(over)].dial));
                else if (row >= BOARD && row < nameRow()) join(from, schematic.at(boardX(), boardY()));
            }
        }
    }

    void soundTap(int row, int column, int slot) {
        if (row >= BOARD && row < nameRow()) {
            if (patch.name.empty()) { newSynth(); return; }
            if (picking) {
                const std::vector<const Kind*> all = choices();
                const int k = choiceAt(boardX(), boardY());
                const bool more = picking == 1 && k == int(all.size());
                picking = more ? 2 : 0;
                if (k >= 0 && k < int(all.size())) addModule(all[size_t(k)]->word);
                return;
            }
            string id = schematic.at(boardX(), boardY());
            if (id == "+") {
                if (patch.modules.size() >= Patch::MOST) say(U"a sound has at most 16 modules");
                else picking = 1;
            } else if (id == selected && patch.find(id)->kind->word == "sample") turnPage(2);
            else if (!id.empty()) { selected = id; knobPage = 0; }
        } else if (row >= nameRow() && row < knobTop()) {
            for (const Name& n : names())
                if ((row >= nameRow() + 2) == (n.row > 0) && column >= n.from - 1 && column <= n.from + int(n.text.size())) {
                    if (!n.draft.part.empty()) showDraft(n.draft);
                    else if (n.synth.empty()) newSynth();
                    else showSynth(n.synth);
                    picking = 0;
                    return;
                }
        } else if (row == knobTop() && slots().size() > 8) knobPage = (knobPage + 1) % (int(slots().size() + 7) / 8);
        else if (slot >= 0) {                  // a tap goes one step through a list
            const Slot s = slots()[size_t(slot)];
            const Dial& d = patch.find(selected)->kind->dials[s.dial];
            if (s.follow >= 0 || (d.curve != Dial::CHOICE && d.curve != Dial::WHOLE)) return;
            const double steps = d.curve == Dial::CHOICE ? double(choicesOf(d).size()) - 1 : d.high - d.low;
            if (steps < 1) return;
            lastEdit = 0;
            remember('k');
            turnSlot(s, slotAmount(s) + ((column - LEFT) % 14 < 6 ? -1 : 1) / steps);
            if (dirtyKnob) runKnob();
            if (quiet()) strike();
        }
    }

    // ---- adding a module

    std::vector<const Kind*> choices() const {
        std::vector<const Kind*> all;
        for (const Kind& k : kinds()) if (k.role != Kind::OUT && k.ready == (picking == 2)) all.push_back(&k);
        return all;
    }

    static constexpr int PICK_W = 226, PICK_X = 20, PICK_Y = 64, PICK_STEP_X = 266;
    int pickStep() const { return picking == 2 ? 60 : 104; }
    int pickHeight() const { return picking == 2 ? 50 : 84; }

    int choiceAt(int x, int y) const {
        int column = (x - PICK_X) / PICK_STEP_X, row = (y - PICK_Y) / pickStep(), k = row * 3 + column;
        return x < PICK_X || y < PICK_Y || column > 2 || k >= int(choices().size()) + (picking == 1) ? -1 : k;
    }

    void addModule(const string& word) {
        if (kindOf(word)->role == Kind::SPACE && patch.find(word)) { say(U"there is one " + decode(word) + U" in a sound"); return; }
        remember('x');
        selected = patch.add(word);
        knobPage = 0;
        changePatch();
        if (kindOf(word)->role == Kind::MOVER) say(U"now drag it onto what it should move");
    }

    // ---- drawing it

    struct Name { string synth; Text text; int from, row; Draft draft; };

    // The synths to choose from, as far as they fit, and "+ new".
    std::vector<Name> names() const {
        std::vector<Name> all;
        std::vector<string> known = synthNames();
        std::vector<Draft> parts(known.size());
        size_t first = 0;
        size_t here = size_t(std::find(known.begin(), known.end(), patch.name) - known.begin());
        std::map<string, int> sounds;
        const std::vector<Draft> open = drafts();
        for (const Draft& d : open) sounds[d.part]++;
        for (const Draft& d : open) {
            if (d.part == draft.part && d.sound == draft.sound && d.n == draft.n) here = known.size();
            known.push_back(sounds[d.part] > 1 ? d.sound + (d.n.empty() ? "" : ":" + d.n) : d.part);
            parts.push_back(d);
        }
        // Two rows of them, with the one after this in sight to go on from there.
        const size_t next = std::min(here + 1, known.empty() ? 0 : known.size() - 1);
        for (bool seen = known.empty(); ; first++) {
            all.clear();
            int at = LEFT, row = 0;
            for (size_t i = first; i < known.size(); i++) {
                const int size = int(known[i].size());
                if (at + size > screen.cols - LEFT - (row ? 0 : 8)) { at = LEFT; if (++row > 1) break; }
                all.push_back({parts[i].part.empty() ? known[i] : "", decode(known[i]), at, row * 2, parts[i]});
                at += size + 3;
                seen = seen || i == next;
            }
            if (seen || first >= next) break;
        }
        all.push_back({"", U"+ new", screen.cols - LEFT - 5, 0, {}});
        return all;
    }

    void drawSound() {
        if (!board.width) board.resize(screen.cols * screen.cw, BOARD_ROWS * screen.ch);
        const Live l = live();
        auto write = [this](Canvas& c, int x, int y, const string& s, Colour colour, bool bold) { screen.text(c, x, y, decode(s), colour, bold); };
        if (patch.name.empty()) {
            board.fill(0, 0, board.width, board.height, BACK);
            write(board, board.width / 2 - 17 * 7, board.height / 2 - 28, "no sounds yet", AMBER, true);
            write(board, board.width / 2 - 17 * 7, board.height / 2 + 14, "tap to build one", DIM, false);
        } else if (picking) drawChoices();
        else {
            schematic.arrange(patch, board.width, board.height);
            schematic.draw(board, patch, selected, l, drawn, write);
            const Schematic::Box* b = schematic.find(dragFrom);
            if (b && finger.moved) {
                const Colour colour = patch.find(dragFrom)->is(Kind::MOVER) ? ORANGE : BRIGHT;
                const Schematic::Box* over = schematic.find(schematic.at(boardX(), boardY()));
                if (over && over->id != "+" && over->id != b->id) board.frame(over->x - 6, over->y - 6, over->w + 12, over->h + 12, 3, PALETTE[colour]);
                board.line(b->x + b->w / 2, b->y + b->h / 2, boardX(), boardY(), 4, PALETTE[colour]);
                board.fill(boardX() - 9, boardY() - 9, 18, 18, PALETTE[colour]);
            }
        }
        screen.cover(board, BOARD);

        drawNames();
        drawSlots(l);
    }

    void drawNames() {
        if (now() < hintUntil) screen.text(LEFT, nameRow(), hint.substr(0, size_t(screen.cols - 2 * LEFT)), BRIGHT);
        else for (const Name& n : names()) {
            const bool part = !n.draft.part.empty();
            const bool here = part ? n.draft.part == draft.part && n.draft.sound == draft.sound && n.draft.n == draft.n
                                   : draft.part.empty() && !n.synth.empty() && n.synth == patch.name;
            screen.text(n.from, nameRow() + n.row, n.text, here ? BRIGHT : n.synth.empty() && !part ? AMBER : DIM, here);
        }
    }

    void drawChoices() {
        board.fill(0, 0, board.width, board.height, BACK);
        screen.text(board, PICK_X, 18, picking == 2 ? U"add a synth of superdirt" : U"add a module", BRIGHT, true);
        int i = 0;
        for (const Kind* k : choices()) {
            int x = PICK_X + i % 3 * PICK_STEP_X, y = PICK_Y + i / 3 * pickStep(), h = pickHeight();
            i++;
            const bool gone = k->role == Kind::SPACE && patch.find(k->word);
            const Colour colour = gone ? DIM : k->role == Kind::MOVER ? ORANGE : AMBER;
            board.frame(x, y, PICK_W, h, 1, k->role == Kind::MOVER ? EMBER : FAINT);
            board.corners(x, y, PICK_W, h, 14, 3, PALETTE[colour]);
            const string label = picking == 2 && k->word.size() > 14 ? k->word.substr(0, 14) : k->word;
            screen.text(board, x + 14, y + (picking == 2 ? 11 : 12), decode(label), colour, true);
            if (picking == 2) continue;
            const char32_t* role = k->role == Kind::SOURCE ? U"makes sound" : k->role == Kind::MOVER ? U"moves knobs" : k->role == Kind::SPACE ? U"space" : U"shapes sound";
            screen.text(board, x + 14, y + 50, role, DIM);
        }
        if (picking == 1) {
            const int x = PICK_X + i % 3 * PICK_STEP_X, y = PICK_Y + i / 3 * pickStep();
            board.corners(x, y, PICK_W, pickHeight(), 14, 3, PALETTE[BRIGHT]);
            screen.text(board, x + 14, y + 12, U"superdirt", BRIGHT, true);
            screen.text(board, x + 14, y + 50, U"ready synths >", DIM);
        }
    }

    void drawSlots(const Live& l) {
        const int top = knobTop(), BAR = 11;
        const Module* m = patch.find(selected);
        int from = LEFT;
        const std::vector<Slot> all = slots();
        if (m) {
            screen.text(LEFT, top, decode(m->id), m->is(Kind::MOVER) ? ORANGE : BRIGHT, true);
            from += int(m->id.size()) + 1;
        }
        int end = screen.cols - LEFT;
        if (all.size() > 8) {
            Text more = decode(std::to_string(knobPage + 1) + "/" + std::to_string((all.size() + 7) / 8));
            screen.text(end - int(more.size()), top, more, BRIGHT);
            end -= int(more.size()) + 1;
        }
        for (int c = from; c < end; c++) screen.put(c, top, U'─', DIM);
        for (size_t i = size_t(knobPage) * 8; m && i < all.size() && i < size_t(knobPage + 1) * 8; i++) {
            const Dial& d = m->kind->dials[all[i].dial];
            const Position& p = m->dials[all[i].dial];
            const int at = int(i % 8), c = LEFT + at % 4 * 14, r = top + 2 + at / 4 * 4;
            const bool wire = all[i].follow >= 0;
            if (d.curve == Dial::CHOICE) {
                screen.text(c, r, decode(d.word), AMBER);
                screen.text(c, r + 1, decode(p.choice).substr(0, size_t(BAR)), BRIGHT);
                continue;
            }
            const Text value = decode(writeNumber(wire ? p.follows[size_t(all[i].follow)].amount : p.value));
            Text label = wire ? U"~" + decode(p.follows[size_t(all[i].follow)].mover) : decode(d.word);
            label.resize(std::min(label.size(), size_t(BAR) - 1 - std::min(value.size(), size_t(5))));
            screen.text(c, r, label, wire ? ORANGE : AMBER);
            screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
            const double amount = slotAmount(all[i]);
            const bool middle = wire || d.low < 0;                             // the bar starts in the middle
            const int filled = int(std::lround(amount * BAR)), half = BAR / 2, stands = std::min(int(amount * BAR), BAR - 1);
            for (int x = 0; x < BAR; x++) {
                bool on = middle ? x >= std::min(stands, half) && x <= std::max(stands, half) : x < filled;
                screen.put(c + x, r + 1, on ? U'━' : U'─', on ? wire ? ORANGE : BRIGHT : DIM);
            }
            if (!wire && !p.follows.empty())                                   // where it is moved to right now
                screen.put(c + std::min(int(Schematic::standing(patch, *m, all[i].dial, l) * BAR), BAR - 1), r + 1, U'━', ORANGE);
        }
    }

    // ---- the scanner: a sample as a landscape

    bool scanning = false;                    // it is open, on the sound page
    struct Pick { string name; int n = 0; } look;     // the sample to see, not always the one in use
    std::map<string, Landscape> landscapes;
    int pieces = 8, picked = -1;
    struct Heard { double start = -1e9, from = 0, to = 1; } heard;     // the last try
    double heardAt = 0;
    Scanner::Zone dragEnd = Scanner::NOTHING;
    int dragList = -1;                        // 0: the folders, 1: the numbers
    Pick dragLook;

    // The sample module that it is about.
    const Module* sampleModule() const {
        const Module* m = patch.find(selected);
        if (m && m->kind->word == "sample") return m;
        for (const Module& other : patch.modules) if (other.kind->word == "sample") return &other;
        return nullptr;
    }

    static int countOf(const string& name) { return int(sampleFiles(name).size()); }

    bool inUse() const {
        const Module* m = sampleModule();
        const int count = std::max(countOf(look.name), 1);
        return m && m->dials[0].choice == look.name && int(m->dials[1].value) % count == look.n;
    }

    void lookAtModule() {
        const Module* m = sampleModule();
        if (m && countOf(m->dials[0].choice)) look = {m->dials[0].choice, int(m->dials[1].value) % countOf(m->dials[0].choice)};
        else if (look.name.empty() && !sampleNames().empty()) look = {countOf("breaks125") ? "breaks125" : sampleNames()[0], 0};
        picked = -1;
        Block b;
        const string part = playingPart();
        if (findPart(part, b)) if (int n = readSteps(b).pieces) pieces = n;
    }

    const Landscape& landscape() {
        const string id = look.name + ":" + std::to_string(look.n);
        auto it = landscapes.find(id);
        if (it != landscapes.end()) return it->second;
        if (landscapes.size() > 60) landscapes.clear();
        const auto& files = sampleFiles(look.name);
        return landscapes[id] = files.empty() ? Landscape{} : Landscape::of(readWave(sampleFolder() + look.name + "/" + files[size_t(look.n)], true));
    }

    double pieceFrom() const { return inUse() ? sampleModule()->dials[3].value : 0; }
    double pieceTo() const { return inUse() ? std::max(sampleModule()->dials[4].value, pieceFrom() + .001) : 1; }

    // Plays the sample as it is in the file, or a piece of it.
    void tryOut(double from, double to) {
        if (!started) { say(U"the sound is still starting"); return; }
        if (look.name.empty()) return;
        Controls c;
        c["n"] = Atom(double(look.n));
        c["begin"] = Atom(from);
        c["end"] = Atom(to);
        c["cut"] = Atom(1.0);                  // the next one stops this one
        c["raw"] = Atom(1.0);                  // even if a synth has the same name
        player.strike(look.name, 60, 0.4, c);
        heard = {now() + 0.03, from, to};
        heardAt = now();
    }
    void tryPiece(int k) {
        const double from = pieceFrom(), size = (pieceTo() - from) / pieces;
        tryOut(from + k * size, from + (k + 1) * size);
    }

    // The part that plays this sound: the one at the cursor, or the first.
    string playingPart() const {
        if (!draft.part.empty()) return draft.part;
        string first;
        Block b{0, -1}, here;
        const bool in = blockAt(line, here);
        for (int i = 0; i < int(lines.size()); i = std::max(b.last, i) + 1) {
            if (blank(lines[i]) || lines[i][0] == U' ' || !blockAt(i, b) || b.first != i || partOf(lines[i]).empty() || patch.name.empty()) continue;
            for (const SoundText& s : soundTexts(b))
                for (const Word& w : soundWords(plain(lines[s.line]), s.from, s.to))
                    if (w.sound == patch.name) {
                        if (in && here.first == b.first) return partOf(lines[i]);
                        if (first.empty()) first = partOf(lines[i]);
                    }
        }
        return first;
    }

    // ---- steps, which are a line like "slice 8 0 3 ~ 2" in the part

    struct Steps {
        int line = -1, pieces = 0;
        std::vector<int> all = std::vector<int>(16, -1);
        std::vector<std::pair<int, int>> words;                // from and to of each in the line
        bool byHand = false;                                   // more than steps can show
    };

    Steps readSteps(const Block& b) const {
        Steps s;
        const size_t indent = indentOf(b);
        for (int i = b.first + 1; i <= b.last; i++) {
            const string l = plain(lines[i]).substr(0, Compiler::comment(plain(lines[i])));
            if (l.find_first_not_of(' ') != indent || l.compare(indent, 6, "slice ") != 0) continue;
            if (s.line >= 0) { s.byHand = true; break; }
            s.line = i;
            std::vector<int> found;
            for (size_t at = indent + 5; (at = l.find_first_not_of(' ', at)) != string::npos;) {
                const size_t end = std::min(l.find(' ', at), l.size());
                const string w = l.substr(at, end - at);
                const bool number = w.find_first_not_of("0123456789") == string::npos && w.size() < 4;
                if (!s.pieces) s.pieces = number ? std::max(1, atoi(w.c_str())) : 1;
                else {
                    if (!number && w != "~" && w != "-") s.byHand = true;
                    found.push_back(number ? atoi(w.c_str()) % s.pieces : -1);
                    s.words.push_back({int(at), int(end)});
                }
                at = end;
            }
            const size_t n = found.size();
            if (n != 1 && n != 2 && n != 4 && n != 8 && n != 16) s.byHand = true;
            else for (size_t k = 0; k < n; k++) s.all[k * 16 / n] = found[k];
        }
        return s;
    }

    static Text writeSteps(int pieces, std::vector<int> all) {
        while (all.size() > 1) {                               // as short as it can be
            bool half = true;
            for (size_t i = 1; i < all.size(); i += 2) half = half && all[i] < 0;
            if (!half) break;
            for (size_t i = 0; i < all.size() / 2; i++) all[i] = all[i * 2];
            all.resize(all.size() / 2);
        }
        string s = "slice " + std::to_string(pieces);
        for (int k : all) s += k < 0 ? " ~" : " " + std::to_string(k);
        return decode(s);
    }

    void runPart(const string& part) {
        Block b;
        if (started && playing.count(part) && findPart(part, b)) evaluate(blockText(b));
    }

    // Adds a part at the end and returns its name.
    string newPart(const string& wanted, const string& sound) {
        string name;
        for (char c : wanted) if (isalnum(static_cast<unsigned char>(c)) || c == '_') name += c;
        if (name.empty() || !isalpha(static_cast<unsigned char>(name[0]))) name = "s" + name;
        const string base = name;
        Block b;
        for (int i = 2; findPart(name, b) || name == "tempo" || name == "synth"; i++) name = base + std::to_string(i);
        while (lines.size() > 1 && blank(lines.back())) lines.pop_back();
        line = std::min(line, int(lines.size()) - 1);
        col = std::clamp(col, 0, int(lines[line].size()));
        lines.push_back(U"");
        lines.push_back(decode(name + ": " + sound));
        changed = now();
        return name;
    }

    void setStep(int i) {
        string part = playingPart();
        Block b;
        if (!inUse()) { say(U"tap use it first"); return; }
        if (!findPart(part, b)) {
            remember('x');
            part = newPart(patch.name, patch.name);
            say(U"added the part " + decode(part) + U". start plays it");
            findPart(part, b);
        } else remember('x');
        Steps s = readSteps(b);
        if (s.line < 0) {
            static const std::set<string> OWN = {"notes", "note", "chords", "chord", "rhythm", "euclid", "n"};
            for (int k = b.first + 1; k <= b.last; k++) {
                std::istringstream in(plain(lines[k]));
                string word;
                in >> word;
                if (OWN.count(word)) { say(decode(part) + U" has its rhythm from " + decode(word)); history.pop_back(); return; }
            }
            const std::vector<SoundText> at = soundTexts(b);
            if (at.empty()) return;
            // The steps make the rhythm now, so the sound itself is always there.
            const string sound = draft.part.empty() ? patch.name : draft.sound + (draft.n.empty() ? "" : ":" + draft.n);
            const string l = plain(lines[at[0].line]).substr(at[0].from, at[0].to - at[0].from);
            const size_t from = l.find_first_not_of(' '), to = l.find_last_not_of(' ');
            if (from == string::npos || l.substr(from, to - from + 1) != sound) {
                const bool more = at[0].to < lines[at[0].line].size();
                lines[at[0].line].replace(at[0].from, at[0].to - at[0].from, (at[0].from && lines[at[0].line][at[0].from - 1] == U' ' ? U"" : U" ") + decode(sound) + (more ? U" " : U""));
                say(U"the steps make the rhythm of " + decode(part) + U" now");
            }
            const size_t indent = indentOf(b);
            lines.insert(lines.begin() + at[0].line + 1, Text(indent, U' '));
            if (line > at[0].line) line++;
            s.line = at[0].line + 1;
        }
        int& step = s.all[size_t(i)];
        const int wanted = std::max(picked, 0) % pieces;
        step = step == wanted ? -1 : wanted;
        if (std::all_of(s.all.begin(), s.all.end(), [](int k) { return k < 0; })) {
            lines.erase(lines.begin() + s.line);
            if (line >= s.line && line > 0) line--;
        } else {
            const string old = plain(lines[s.line]);
            const Text comment = lines[s.line].substr(Compiler::comment(old));
            const size_t indent = std::min(old.find_first_not_of(' '), old.size());
            lines[s.line] = Text(indent, U' ') + writeSteps(pieces, s.all) + (comment.empty() ? U"" : U" " + comment);
        }
        col = std::clamp(col, 0, int(lines[line].size()));
        changed = now();
        if (playing.count(part)) runPart(part);
        else if (step >= 0 || wanted >= 0) tryPiece(wanted);
    }

    // Other pieces, with the steps where they were as well as that goes.
    void cutInto(int n) {
        Block b;
        const string part = playingPart();
        if (findPart(part, b)) {
            Steps s = readSteps(b);
            if (s.line >= 0 && s.byHand) { say(U"these slices were written by hand"); return; }
            if (s.line >= 0 && s.pieces != n) {
                remember('x');
                for (int& k : s.all) if (k >= 0) k = std::min(k * n / s.pieces, n - 1);
                const string old = plain(lines[s.line]);
                const Text comment = lines[s.line].substr(Compiler::comment(old));
                lines[s.line] = Text(old.find_first_not_of(' '), U' ') + writeSteps(n, s.all) + (comment.empty() ? U"" : U" " + comment);
                col = std::clamp(col, 0, int(lines[line].size()));
                changed = now();
                runPart(part);
            }
        }
        if (picked >= 0) picked = std::min(picked * n / pieces, n - 1);
        pieces = n;
    }

    // Puts the sample on the screen into the sound.
    void useLook() {
        Block own;
        const string word = look.name + (look.n ? ":" + std::to_string(look.n) : "");
        remember('x');
        if (patch.name.empty()) {
            showDraft({newPart(look.name, word), look.name, look.n ? std::to_string(look.n) : ""});
            return;
        }
        if (!draft.part.empty() && !findSynth(look.name, own) && sampleModule()) {     // only another name in the part
            Block b;
            if (!findPart(draft.part, b)) return;
            for (const SoundText& s : soundTexts(b)) {
                const std::vector<Word> words = soundWords(plain(lines[s.line]), s.from, s.to);
                for (size_t i = words.size(); i-- > 0;)
                    if (words[i].sound == draft.sound && words[i].n == draft.n) lines[s.line].replace(words[i].from, words[i].to - words[i].from, decode(word));
            }
            col = std::clamp(col, 0, int(lines[line].size()));
            const string part = draft.part;
            showDraft({part, look.name, look.n ? std::to_string(look.n) : ""});
            runPart(part);
            return;
        }
        if (!sampleModule()) {
            const string id = patch.add("sample");
            if (id.empty()) { say(U"a sound has at most 16 modules"); return; }
            selected = id;
        }
        const Pick chosen = look;
        Module& m = *patch.find(sampleModule()->id);
        m.dials[0].choice = chosen.name;
        m.dials[1].value = chosen.n;
        m.dials[1].written = chosen.n > 0;
        m.dials[3].value = 0;
        m.dials[4].value = 1;
        writeSynth();
        runKnob();
    }

    // ---- touching it

    void scanFinger(int row, int column) {
        if (finger.down && finger.fresh) {
            finger.fresh = finger.moved = false;
            finger.ours = true;
            finger.x0 = finger.x;
            finger.y0 = finger.y;
            dragEnd = Scanner::NOTHING;
            dragList = -1;
            if (row > knobTop() && row < buttonTop()) { dragList = row >= knobTop() + 5; dragLook = look; return; }
            if (row < BOARD || row >= nameRow()) return;
            const ScanView v = scanView();
            const Scanner::Spot s = Scanner::at(v, boardX(), boardY());
            if (s.zone == Scanner::SLICE) { picked = s.index; tryPiece(picked); }
            else if (s.zone == Scanner::PIECES) cutInto(Scanner::cuts()[size_t(s.index)]);
            else if (s.zone == Scanner::STEP) setStep(s.index);
            else if (s.zone == Scanner::OFFER) useLook();
            else if (s.zone == Scanner::BEGIN || s.zone == Scanner::END) {
                if (inUse()) dragEnd = s.zone;
                else say(U"tap use it first");
            }
        } else if (finger.down && finger.ours) {
            const int dx = finger.x - finger.x0;
            if (std::abs(dx) + std::abs(finger.y - finger.y0) > 10 && !finger.moved) {
                finger.moved = true;
                if (dragEnd) { lastEdit = 0; remember('k'); }
            }
            if (!finger.moved) return;
            if (dragEnd) {
                Module& m = *patch.find(sampleModule()->id);
                const bool end = dragEnd == Scanner::END;
                const double u = std::round(Scanner::place(boardX(), Scanner::STRIP) * 1000) / 1000;
                double& v = m.dials[end ? 4 : 3].value;
                const double before = v;
                v = end ? std::max(u, m.dials[3].value + .01) : std::min(u, m.dials[4].value - .01);
                if (v != before) writeSynth();
            } else if (dragList >= 0) {        // small moves are exact, wide ones go far
                const int by = int(std::lround(std::pow(std::abs(dx) / 30.0, 1.4))) * (dx < 0 ? 1 : -1);
                step(dragLook, dragList, by, now() - heardAt > 0.12);
            }
        } else if (!finger.down && finger.ours) {
            finger.ours = false;
            const bool list = dragList >= 0, end = dragEnd != Scanner::NOTHING;
            if (end && finger.moved) { runKnob(); tryOut(pieceFrom(), pieceTo()); }
            else if (list && finger.moved) { if (unheard) tryLook(); }
            else if (list) {
                for (const Item& i : items(dragList)) if (column >= i.from - 1 && column <= i.from + int(i.text.size())) { step(look, dragList, i.index - indexOf(dragList), true); break; }
            } else if (!finger.moved && row >= nameRow() && row < knobTop()) scanName(row, column);
            dragList = -1;
            dragEnd = Scanner::NOTHING;
        }
    }

    bool unheard = false;                     // passed by without playing

    void tryLook() { unheard = false; tryOut(pieceFrom(), pieceTo()); }

    int indexOf(int list) const {
        if (list) return look.n;
        const auto& all = sampleNames();
        return int(std::lower_bound(all.begin(), all.end(), look.name) - all.begin());
    }

    // Goes some steps through the folders, or through the samples of this one.
    void step(const Pick& from, int list, int by, bool aloud) {
        const auto& all = sampleNames();
        if (all.empty()) return;
        Pick to = from;
        if (list) to.n = std::clamp(from.n + by, 0, std::max(countOf(from.name) - 1, 0));
        else {
            const int at = int(std::lower_bound(all.begin(), all.end(), from.name) - all.begin());
            to.name = all[size_t(std::clamp(at + by, 0, int(all.size()) - 1))];
            if (to.name != from.name) to.n = 0;
        }
        if (to.name != look.name || to.n != look.n) { look = to; picked = -1; unheard = true; }
        else if (aloud && !finger.down) unheard = true;                        // again, by a tap
        if (unheard && aloud) tryLook();
    }

    void scanName(int row, int column) {
        for (const Name& n : names())
            if ((row >= nameRow() + 2) == (n.row > 0) && column >= n.from - 1 && column <= n.from + int(n.text.size())) {
                if (!n.draft.part.empty()) showDraft(n.draft);
                else if (!n.synth.empty()) showSynth(n.synth);
                else {                         // "+ new" is a part that plays this sample
                    remember('x');
                    const string part = newPart(look.name, look.name + (look.n ? ":" + std::to_string(look.n) : ""));
                    if (showDraft({part, look.name, look.n ? std::to_string(look.n) : ""})) say(U"added the part " + decode(part) + U". start plays it");
                }
                return;
            }
    }

    // ---- drawing it

    ScanView scanView() {
        ScanView v;
        v.title = look.name + ":" + std::to_string(look.n);
        v.from = pieceFrom();
        v.to = pieceTo();
        v.pieces = pieces;
        v.picked = picked;
        v.steps.assign(16, -1);
        if (!inUse()) v.offer = sampleModule() || patch.name.empty() ? "use it" : "add it";
        const double seconds = std::max(landscape().seconds, .001);
        char length[24];
        snprintf(length, sizeof length, "   %.2f s", seconds * (v.to - v.from));
        v.title += length;
        if (!v.offer.empty()) v.stepsNote = sampleModule() || patch.name.empty() ? "use it to play its slices in steps" : "add it to this sound to use it there";
        const double u = heard.from + (drawn - heard.start) / seconds;
        if (drawn >= heard.start && u < heard.to) v.heads.push_back(u);

        Block b;
        const string part = playingPart();
        if (!v.offer.empty() || !findPart(part, b)) return v;
        const Steps s = readSteps(b);
        if (s.byHand) v.stepsNote = "slices written by hand, see the code";
        v.steps = s.all;
        for (const Light& l : lights) {
            int at, shift;
            if (l.part != part || l.start > drawn || !locate(l, at, shift)) continue;
            double from = 0, to = 1;
            if (s.line >= 0) {
                if (at != s.line) continue;
                size_t k = 0;
                while (k < s.words.size() && s.words[k].first != l.from + shift) k++;
                if (k == s.words.size()) continue;
                const size_t place = k * 16 / s.words.size();
                if (!s.byHand && l.end > drawn) v.lit[place] = true;
                const int piece = atoi(plain(lines[at]).substr(size_t(s.words[k].first), size_t(s.words[k].second - s.words[k].first)).c_str());
                from = double(piece % s.pieces) / s.pieces;
                to = from + 1. / s.pieces;
            }
            const double head = v.from + from * (v.to - v.from) + (drawn - l.start) / seconds;
            if (head < v.from + to * (v.to - v.from)) v.heads.push_back(head);
        }
        return v;
    }

    struct Item { Text text; int from, index; };

    // A list to flick through, with the one in use in the middle.
    std::vector<Item> items(int list) const {
        const int count = list ? countOf(look.name) : int(sampleNames().size()), here = indexOf(list);
        auto text = [&](int i) { return decode(list ? std::to_string(i) : sampleNames()[size_t(i)]); };
        std::vector<Item> all;
        if (here >= count) return all;
        const int middle = screen.cols / 2 - int(text(here).size()) / 2;
        for (int i = here, at = middle; i < count; i++) {
            const Text t = text(i);
            if (at + int(t.size()) > screen.cols - LEFT) break;
            all.push_back({t, at, i});
            at += int(t.size()) + 3;
        }
        for (int i = here - 1, at = middle; i >= 0; i--) {
            const Text t = text(i);
            at -= int(t.size()) + 3;
            if (at < LEFT) break;
            all.push_back({t, at, i});
        }
        return all;
    }

    void drawScan() {
        auto write = [this](Canvas& c, int x, int y, const string& s, Colour colour, bool bold) { screen.text(c, x, y, decode(s), colour, bold); };
        Scanner::draw(board, landscape(), scanView(), write);
        screen.cover(board, BOARD);
        drawNames();
        const int top = knobTop();
        const Text place = decode(std::to_string(indexOf(0) + 1) + "/" + std::to_string(sampleNames().size()));
        screen.text(LEFT, top, U"samples", BRIGHT, true);
        for (int c = LEFT + 8; c < screen.cols - LEFT - int(place.size()) - 1; c++) screen.put(c, top, U'─', DIM);
        screen.text(screen.cols - LEFT - int(place.size()), top, place, DIM);
        for (int list = 0; list < 2; list++) {
            const int row = top + (list ? 6 : 3), here = indexOf(list);
            for (const Item& i : items(list)) {
                screen.text(i.from, row, i.text, i.index == here ? BRIGHT : DIM, i.index == here);
                for (int c = 0; i.index == here && c < int(i.text.size()); c++) screen.put(i.from + c, row + 1, U'━', BRIGHT);
            }
        }
    }

    // ---- drawing

    void arrange() {
        layout.clear();
        int width = codeWidth();
        for (int i = 0; i < int(lines.size()); i++) {
            int size = int(lines[i].size());
            for (int from = 0; from == 0 || from < size; from += width)
                layout.push_back({i, from, std::min(from + width, size), 0, {}, false});
            if (size && size % width == 0 && line == i && col == size) layout.push_back({i, size, size, 0, {}, false});
            Block b;
            if (blockAt(i, b) && i <= b.last) {
                auto it = messages.find(blockText(b));
                if (it == messages.end() || i != (it->second.line < 0 ? b.last : std::min(b.first + it->second.line, b.last))) continue;
                int part = 0;
                for (const Text& t : it->second.lines) {
                    for (size_t at = 0; at < t.size() && part < 6;) {
                        size_t size = std::min(t.size() - at, size_t(width - 2));
                        size_t space = t.rfind(U' ', at + size);
                        if (at + size < t.size() && space != Text::npos && space > at) size = space - at + 1;
                        size = std::min(size, size_t(width - 1));
                        layout.push_back({-1, 0, 0, part++, t.substr(at, size), it->second.error});
                        at += size;
                    }
                }
            }
        }
    }

    void draw() {
        if (wantSound && !panel) openSound();
        if (page == SOUND_PAGE) {
            screen.clear();
            drawHeader();
            if (scanning) {
                if (!board.width) board.resize(screen.cols * screen.cw, BOARD_ROWS * screen.ch);
                drawScan();
            } else drawSound();
            drawButtons(scanning ? playingPart() : "");
            screen.flush(false);
            return;
        }
        arrange();
        int height = codeBottom() - TOP, cursorRow = 0;
        for (int i = 0; i < int(layout.size()); i++)
            if (layout[i].line == line && col >= layout[i].from) cursorRow = i;
        if (follow) {
            // Show the messages under the block too, if they fit.
            int bottom = cursorRow;
            Block b;
            if (blockAt(line, b))
                for (int i = cursorRow + 1; i < int(layout.size()) && layout[i].line <= b.last && i < cursorRow + height; i++)
                    if (layout[i].line < 0) bottom = i;
            if (bottom >= scroll + height) scroll = bottom - height + 1;
            if (cursorRow < scroll) scroll = cursorRow;
            follow = false;
        }
        scroll = std::clamp(scroll, 0, std::max(0, int(layout.size()) - height));

        screen.clear();
        drawHeader();

        std::map<std::pair<int, int>, Glow> glow;       // line and column
        for (const Light& l : lights) {
            int at, shift;
            if (l.start > drawn || l.end <= drawn || !locate(l, at, shift)) continue;
            Glow g = drawn < flashEnd(l) ? HIT : HELD;
            for (int c = l.from + shift; c < l.to + shift; c++) glow[{at, c}] = std::max(glow[{at, c}], g);
        }

        Block current{-1, -1};
        bool inBlock = blockAt(line, current);
        for (int r = 0; r < height && r + scroll < int(layout.size()); r++) {
            const Visual& v = layout[r + scroll];
            int row = TOP + r;
            if (v.line < 0) {
                if (v.message == 0) screen.put(LEFT, row, v.error ? U'!' : U'=', BRIGHT, true, v.error);
                screen.text(CODE + 2, row, v.text, v.error ? BRIGHT : AMBER);
                continue;
            }
            Block b;
            string part;
            Colour colour = AMBER;
            if (blockAt(v.line, b)) {
                part = partOf(blockText(b));
                auto it = playing.find(part);
                const string synth = synthOf(lines[b.first]);
                bool on = it != playing.end() && !it->second;
                colour = on || synths.count(synth) ? AMBER : DIM;
                if (inBlock && b.first == current.first) colour = BRIGHT;
                if (on && v.line == b.first && v.from == 0) screen.put(LEFT, row, U'●', colour);
            }
            int name = !part.empty() && v.line == b.first ? int(part.size()) : 0;
            for (int c = v.from; c < v.to; c++) {
                auto it = glow.find({v.line, c});
                Glow g = it == glow.end() ? NONE : it->second;
                screen.put(CODE + c - v.from, row, lines[v.line][c], g ? BRIGHT : colour, c < name, false, g);
            }
        }
        int at = cursorRow - scroll;
        if (at >= 0 && at < height) {
            char32_t under = col < int(lines[line].size()) ? lines[line][col] : U' ';
            screen.put(CODE + col - layout[cursorRow].from, TOP + at, under, BRIGHT, false, true);
        }

        if (panel) drawPanel();
        else drawKnobs(inBlock ? &current : nullptr);
        drawButtons(inBlock ? partOf(blockText(current)) : "");
        sweep();
        screen.flush(false);
    }

    void drawHeader() {
        screen.text(LEFT, 1, U"slop2", BRIGHT, true);
        Text status;
        if (!started) status = U"starting";
        else {
            char s[64], load[32] = "no audio";
            if (cpuTime > now() - 4) snprintf(load, sizeof load, "cpu %.0f%%", cpu);
            snprintf(s, sizeof s, "%g bpm   %s", std::round(player.tempo() * 10) / 10, load);
            status = decode(s);
        }
        screen.text(screen.cols - 2 - int(status.size()), 1, status, DIM);
        const Text tabs[] = {U"code", U"sound", U"scan"};
        const int here = page == CODE_PAGE ? 0 : scanning ? 2 : 1;
        for (int i = 0, at = 10; i < 3; at += int(tabs[i++].size()) + 3) {
            screen.text(at, 1, tabs[i], i == here ? BRIGHT : DIM, i == here);
            for (int c = 0; i == here && c < int(tabs[i].size()); c++) screen.put(at + c, 2, U'━', BRIGHT);
        }
    }

    void drawButtons(const string& part) {
        auto it = playing.find(part);
        bool muted = it != playing.end() && it->second;
        const bool sound = page == SOUND_PAGE, scan = sound && scanning;
        const Text keys[] = {U"^E", sound ? U"^D" : U"^T", U"^K", U"^Z"};
        const Text names[] = {sound ? U"play" : U"run", scan ? it == playing.end() ? U"start" : muted ? U"unmute" : U"mute" : sound ? U"remove" : muted ? U"unmute" : U"mute", U"hush", U"undo"};
        for (int i = 0; i < 4; i++) {
            int c = LEFT + i * 14, row = screen.rows - 2;
            bool lit = i == pressed && now() < pressedUntil;
            if (lit) {
                Text label = keys[i] + U" " + names[i];
                label.resize(11, U' ');
                for (char32_t ch : label) screen.put(c++, row, ch, BRIGHT, false, true);
            } else {
                screen.text(c, row, keys[i], DIM);
                screen.text(c + 3, row, names[i], AMBER);
            }
        }
    }

    // ---- the build-up

    bool animating() const {
        if (page == SOUND_PAGE && (live().age < 1 || (finger.down && finger.moved) || (scanning && (!lights.empty() || now() - heard.start < 3)))) return true;
        return intro || panel || now() < knobsSince + KNOBS_IN;
    }

    static double part(double t, double from, double length) { return std::clamp((t - from) / length, 0.0, 1.0); }

    // Hides the text that the line has not reached yet.
    void sweep() {
        double t = drawn - introSince;
        if (t > SWEEP + 0.4) intro = false;
        screen.scan = -1;
        if (!intro) return;
        int bottom = knobTop() - 1, y = int(part(t, 0, SWEEP) * bottom * screen.ch);
        if (t < SWEEP) screen.scan = y;
        for (int row = 0; row < screen.rows; row++) {
            if (row >= bottom && row < buttonTop()) continue;
            int distance = row < bottom ? y - row * screen.ch : 0;
            for (int c = 0; c < screen.cols; c++) {
                Cell& cell = screen.at(c, row);
                if (row >= bottom) {                            // the buttons, typed from the left
                    if (c > part(t, SWEEP - 0.3, 0.5) * screen.cols) cell = Cell{};
                } else if (distance < screen.ch) {
                    cell = Cell{};
                    if (row % 3 == 1 && c % 5 == 2) { cell.ch = U'·'; cell.colour = DIM; }
                } else if (distance < 4 * screen.ch && t < SWEEP && cell.ch != U' ') {
                    unsigned noise = unsigned(c * 7 + row * 13 + int(t * 30) * 5);
                    if (noise % 4 * screen.ch >= unsigned(distance - screen.ch)) cell.ch = U"#%&/<>=+*$01[]{}"[noise % 16];
                    cell.colour = BRIGHT;
                    cell.inverse = false;
                }
            }
        }
    }

    // Shoots up with every note and falls back.
    double jump() const {
        double most = 0;
        for (const Light& l : lights) if (l.start <= drawn) most = std::max(most, std::exp((l.start - drawn) * 9));
        return most;
    }

    void drawPanel() {
        if (drawn > foldAt + FOLD) {
            panel = false;
            knobsSince = drawn;
            screen.uncover();
            return;
        }
        double t = drawn - panelSince - (intro ? 0.5 : 0), target = 1, kick = started ? jump() : 0;
        if (!loader.done) target = std::min(0.95, (drawn - loader.begun) / loader.expected);
        progress += (target - progress) * 0.25;

        const int row = knobTop() - 1, cw = screen.cw, ch = screen.ch;
        if (!canvas.width) canvas.resize(screen.cols * cw, 10 * ch);
        canvas.fill(0, 0, canvas.width, canvas.height, BACK);
        for (int y = ch; y < canvas.height; y += 2 * ch)
            for (int x = 2 * cw; x < canvas.width - cw; x += 5 * cw) canvas.fill(x, y, 3, 3, FAINT);
        if (t > 0.4) drawWaves(3 * cw, 24, 26 * cw, canvas.height - 48, kick);
        drawStates(32 * cw, 38, t - 0.4);

        // Corners that spread to their places.
        double open = 1 - std::pow(1 - part(t, 0, 0.4), 3);
        if (t > 0) {
            uint32_t colour = PALETTE[kick > 0.3 ? BRIGHT : AMBER];
            int in = int((1 - open) * 60), arm = int(34 * open), x0 = 2 * cw + in, y0 = 6 + in;
            int x1 = canvas.width - 2 * cw - in, y1 = canvas.height - 6 - in;
            for (int x : {x0, x1 - arm}) for (int y : {y0, y1 - 3}) canvas.fill(x, y, arm, 3, colour);
            for (int x : {x0, x1 - 3}) for (int y : {y0, y1 - arm}) canvas.fill(x, y, 3, arm, colour);
        }

        // At the end it closes like a shutter.
        int shut = int(part(drawn, foldAt, FOLD) * canvas.height / 2);
        if (shut) {
            canvas.fill(0, 0, canvas.width, shut, BACK);
            canvas.fill(0, canvas.height - shut, canvas.width, shut, BACK);
            canvas.fill(2 * cw, shut, canvas.width - 4 * cw, 2, PALETTE[BRIGHT]);
            canvas.fill(2 * cw, canvas.height - shut - 2, canvas.width - 4 * cw, 2, PALETTE[BRIGHT]);
        }
        screen.cover(canvas, row);
    }

    // Rows of waves from back to front, each hiding what is behind it. A
    // crosshair follows the point being drawn.
    void drawWaves(int left, int top, int width, int height, double kick) {
        const int ROWS = 12;
        const float time = float(drawn - panelSince), swing = float(height * (0.24 + 0.2 * kick));
        for (int i = 0; i < ROWS && i < progress * ROWS; i++) {
            float depth = float(i) / (ROWS - 1), f = float(i);
            int inset = int((1 - depth) * width * 0.14f), base = top + int(height * (0.3f + depth * 0.68f));
            int span = width - 2 * inset;
            double amount = std::min(progress * ROWS - i, 1.0);
            bool drawing = amount < 1 && !started;
            uint32_t colour = PALETTE[drawing || kick > 0.3 ? BRIGHT : depth < 0.35f ? DIM : AMBER];
            int before = base, y = base, end = int(span * amount);
            for (int x = 0; x < end; x++, before = y) {
                float u = float(x) / span, bell = (u - 0.5f) * 4.2f;
                float wave = std::fabs(std::sin(u * 17 + f * 1.3f + time * 1.6f) * 0.55f + std::sin(u * 31 - f * 0.9f - time * 2.3f) * 0.3f
                                       + std::sin(u * 7 + f * 0.5f + time) * 0.35f);
                y = base - int(std::exp(-bell * bell) * wave * swing);
                canvas.fill(left + inset + x, y, 1, base + 3 - y, BACK);
                canvas.fill(left + inset + x, std::min(before, y), 1, std::abs(y - before) + 2, colour);
            }
            if (drawing) {
                int x = left + inset + end;
                canvas.fill(x, top, 1, height, PALETTE[DIM]);
                canvas.fill(left, y, width, 1, PALETTE[DIM]);
                canvas.fill(x - 4, y - 4, 8, 8, PALETTE[BRIGHT]);
            }
        }
    }

    void drawStates(int left, int top, double t) {
        const int WIDE = 21, ch = screen.ch, cw = screen.cw;
        auto state = [&](int line, const Text& name, const Text& value, bool done) {
            double shown = part(t, line * 0.08, 0.3);
            screen.text(canvas, left, top + line * ch, name.substr(0, size_t(shown * name.size())), done ? BRIGHT : AMBER);
            if (shown == 1) screen.text(canvas, left + (WIDE - int(value.size())) * cw, top + line * ch, value, done ? BRIGHT : DIM);
        };
        double amount = loader.done ? 1 : std::min((drawn - loader.begun) / loader.expected, 0.99);
        Text value = loader.done ? U"ok" : drawn - loader.begun > 60 ? U"no answer" : decode(std::to_string(int(amount * 100)) + "%");
        state(0, U"supercollider", value, loader.done);
        if (t >= 0.3) {
            int y = top + ch + 6, width = WIDE * cw, filled = int(width * amount);
            canvas.fill(left, y, width, 14, FAINT);
            for (int j = 0; j < 14; j++)                        // slanted stripes
                for (int x = 0; x < filled; x++)
                    if ((x + j) % 10 < 6) canvas.fill(left + x, y + j, 1, 1, PALETTE[loader.done ? BRIGHT : AMBER]);
        }
        int parts = 0;
        for (const Text& l : lines) parts += !partOf(l).empty();
        state(3, U"language", U"ok", true);
        state(4, U"parts", decode(std::to_string(parts)), parts > 0);
        state(5, U"audio", audioRate ? decode(std::to_string(audioRate / 1000) + " kHz") : U"wait", audioRate);
        state(6, U"queued", decode(std::to_string(waiting.size())), !waiting.empty());
    }

    void drawKnobs(const Block* b) {
        int top = knobTop(), from = LEFT;
        Text name = b ? decode(partOf(blockText(*b))) : U"";
        const string synth = b ? synthOf(lines[b->first]) : "";
        if (!synth.empty()) {
            screen.text(LEFT, top, decode(synth), BRIGHT, true);
            for (int c = LEFT + int(synth.size()) + 1; c < screen.cols - 2; c++) screen.put(c, top, U'─', DIM);
            screen.text(LEFT, top + 3, U"tap here to see its modules", AMBER);
            return;
        }
        if (name.size() > 40) name.resize(40);
        if (!name.empty()) {
            screen.text(LEFT, top, name, BRIGHT, true);
            from += int(name.size()) + 1;
        }
        for (int c = from; c < screen.cols - 2; c++) screen.put(c, top, U'─', DIM);
        const int BAR = 11;
        for (int i = 0; i < int(KNOBS.size()); i++) {
            double in = part(drawn, knobsSince + i * 0.04, KNOBS_IN - 0.32);   // they rise one after another
            if (in == 0) continue;
            const Knob& knob = KNOBS[i];
            Setting s = !name.empty() ? find(*b, knob) : Setting{};
            int c = LEFT + i % 4 * 14, r = top + 2 + i / 4 * 4;
            screen.text(c, r, knob.label, s.present ? AMBER : DIM);
            Text value = !s.present ? U"" : s.number ? lines[s.line].substr(s.from, s.to - s.from) : U"…";
            if (value.size() > 5) value.resize(5);
            screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
            int filled = s.number ? int(std::lround(knob.toAmount(s.value) * BAR * in)) : 0;
            for (int x = 0; x < BAR; x++) screen.put(c + x, r + 1, x < filled ? U'━' : U'─', x < filled ? BRIGHT : DIM);
        }
    }
};

// ---------------------------------------------------------------- Main

static termios savedTerminal;

// Holds the Pi's own console in graphics mode, so that it stops drawing over
// the UI, and passes a USB keyboard on to the UI's tmux session.
static int console() {
    if (ioctl(0, KDSETMODE, KD_GRAPHICS) != 0) die("cannot take over the console");
    while (system("tmux has-session -t ui 2>/dev/null") != 0) usleep(200000);
    int status = system("tmux attach -t ui");
    ioctl(0, KDSETMODE, KD_TEXT);
    return status != 0;
}

// Asks for all files in a list to be read into memory, in that order. The card
// is about three times faster that way than when programs ask bit by bit.
static int readAhead(const char* list) {
    std::ifstream in(list);
    string path;
    while (std::getline(in, path)) {
        int fd = open(path.c_str(), O_RDONLY);
        if (fd < 0) continue;
        posix_fadvise(fd, 0, 0, POSIX_FADV_WILLNEED);
        close(fd);
    }
    return 0;
}

// Plays every part of a file without a screen, for tests, and tells how much
// time was left for the note that was sent the latest.
static int playFile(const char* path, double seconds) {
    std::ifstream in(path);
    std::vector<std::vector<string>> blocks;
    for (string l; std::getline(in, l);) {
        if (blocks.empty() || (!l.empty() && l[0] != ' ')) blocks.push_back({});
        blocks.back().push_back(l);
    }
    double begun = Player::now();
    Player player;
    for (auto& b : blocks) {
        try {
            Program p = Compiler::compile(b);
            if (p.tempo > 0) player.tempo(p.tempo);
            if (p.patch) { player.synth(measured(*p.patch)); usleep(200000); }
            if (!p.part.empty()) player.play(p.part, p.pattern, 1);
        } catch (const Mistake& m) {
            fprintf(stderr, "%s: %s\n", b[size_t(m.line)].c_str(), m.text.c_str());
            return 1;
        }
    }
    printf("read in %.1f ms\n", (Player::now() - begun) * 1000);
    size_t lit = 0;
    for (double end = Player::now() + seconds; !quit && Player::now() < end; usleep(50000)) lit += player.lights().size();
    timespec used{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &used);
    printf("least time left %.0f ms, lights %zu, %.2f%% of a core\n", -player.worst() * 1000, lit,
           (double(used.tv_sec) + double(used.tv_nsec) / 1e9) / (Player::now() - begun) * 100);
    for (auto& t : player.troubles()) printf("%s: %s\n", t.first.c_str(), t.second.c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 4 && string(argv[1]) == "--play") {
        signal(SIGTERM, [](int) { quit = 1; });
        return playFile(argv[2], atof(argv[3]));
    }
    if (argc == 3 && string(argv[1]) == "--readahead") return readAhead(argv[2]);
    if (argc == 2 && string(argv[1]) == "--console") return console();
    if (argc < 2) {
        fprintf(stderr, "Usage: %s SESSION_FILE [--chime]\n", argv[0]);
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    for (int s : {SIGTERM, SIGHUP, SIGINT}) signal(s, [](int) { quit = 1; });
    if (isatty(0)) {
        tcgetattr(0, &savedTerminal);
        atexit([] { tcsetattr(0, TCSANOW, &savedTerminal); });
        termios raw = savedTerminal;
        cfmakeraw(&raw);
        tcsetattr(0, TCSANOW, &raw);
        printf("\033[2J\033[HWhat you type here goes to the slop2 screen.\r\n\r\n"
               "Ctrl+E run   Ctrl+T mute   Ctrl+K hush   Ctrl+Z undo   Ctrl+O sound   Ctrl+N scan\r\n"
               "\r\n"
               "Leave with Ctrl+B, then D.\r\n");
        fflush(stdout);
    }
    App(argv[1], argc > 2 && string(argv[2]) == "--chime").run();
}
