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

enum Colour : uint8_t { DIM, AMBER, BRIGHT };
enum Glow : uint8_t { NONE, HELD, HIT };      // behind notes that are playing
static const uint32_t BACK = 0x0A0600;
static const uint32_t PALETTE[] = {0x8C5800, 0xE89600, 0xFFC850};
static const uint32_t FAINT = 0x3C2600;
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
    void cover(const Canvas& canvas, int row) {
        coverFrom = row;
        coverTo = row + canvas.height / ch;
        for (int y = 0; y < canvas.height; y++)
            memcpy(pixels + size_t(oy + row * ch + y) * pitch + ox, &canvas.pixels[size_t(y) * canvas.width], canvas.width * 4);
    }

    void uncover() {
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
            if (p.part.empty()) return;
            keepSent(t, p.part, ++runs);
            player.play(p.part, p.pattern, runs);
            playing.emplace(p.part, false);
            Text missing;
            for (const string& s : p.sounds)
                if (!soundExists(s)) missing += (missing.empty() ? U"" : U", ") + decode(s);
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
        Block b;                              // the tempo counts from the start
        for (int i = 0; i < int(lines.size()); i++)
            if (lines[i].compare(0, 5, U"tempo") == 0 && blockAt(i, b) && partOf(blockText(b)).empty()) evaluate(blockText(b));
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
        }
        for (auto& bad : player.troubles()) {
            playing.erase(bad.first);
            Block b;
            for (int i = 0; i < int(lines.size()); i++)
                if (blockAt(i, b) && b.first == i && partOf(lines[i]) == bad.first) messages[blockText(b)] = {{decode(bad.second)}, true};
        }
        double t = now();
        lights.erase(std::remove_if(lights.begin(), lights.end(), [&](const Light& l) { return l.end < t - 0.1; }), lights.end());
    }

    static double flashEnd(const Light& l) { return l.start + std::min(FLASH, (l.end - l.start) / 2); }

    // When the picture next has to change.
    double nextLight() const {
        double next = 1e18;
        for (const Light& l : lights)
            for (double t : {l.start, flashEnd(l), l.end})
                if (t > drawn) next = std::min(next, t);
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
        if (blank(rest) && (!Compiler::partName(before).empty() || opens(before))) indent += 2;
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
            if (s.size() == 1) return 1;                                  // Escape alone
            if (s[1] == '\r') { runBlock(line); return 2; }               // Alt+Enter
            if (s[1] != '[' && s[1] != 'O') return 2;
            size_t i = 2;
            if (i < s.size() && s[i] == '[') i++;                         // Linux console F1-F5
            while (i < s.size() && (s[i] < '@' || s[i] > '~')) i++;
            if (i >= s.size()) return s.size() > 16 ? s.size() : 0;
            string seq = s.substr(2, i - 1);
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
            case 5: runBlock(line); return 1;                             // Ctrl+E
            case 20: toggle(line); return 1;                              // Ctrl+T
            case 11: hush(); return 1;                                    // Ctrl+K
            case 26: undo(); return 1;                                    // Ctrl+Z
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
            if (ioctl(touch, EVIOCGABS(ABS_X), &info) == 0 && info.maximum > 0) touchMaxX = info.maximum;
            if (ioctl(touch, EVIOCGABS(ABS_Y), &info) == 0 && info.maximum > 0) touchMaxY = info.maximum;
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
            if (!finger.moved && dragKnob < 0) tap(row, column);
            dragKnob = -1;
        }
    }

    void press(int button) {
        pressed = button;
        pressedUntil = now() + 0.15;
        if (button == 0) runBlock(line);
        else if (button == 1) toggle(line);
        else if (button == 2) hush();
        else undo();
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
        runBlock(line);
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
                bool on = it != playing.end() && !it->second;
                colour = on ? AMBER : DIM;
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

    void drawButtons(const string& part) {
        auto it = playing.find(part);
        bool muted = it != playing.end() && it->second;
        const Text keys[] = {U"^E", U"^T", U"^K", U"^Z"};
        const Text names[] = {U"run", muted ? U"unmute" : U"mute", U"hush", U"undo"};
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

    bool animating() const { return intro || panel || now() < knobsSince + KNOBS_IN; }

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
               "Ctrl+E run   Ctrl+T mute   Ctrl+K hush   Ctrl+Z undo\r\n"
               "\r\n"
               "Leave with Ctrl+B, then D.\r\n");
        fflush(stdout);
    }
    App(argv[1], argc > 2 && string(argv[2]) == "--chime").run();
}
