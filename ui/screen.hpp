// The screen: a grid of amber text drawn right into the framebuffer, and
// canvases over it for pictures.

#pragma once

#include "schematic.hpp"
#include "text.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static bool exists(const char* path) { return access(path, F_OK) == 0; }

[[noreturn]] static void die(const string& message) {
    fprintf(stderr, "ui: %s: %s\n", message.c_str(), strerror(errno));
    exit(1);
}

// ---------------------------------------------------------------- Screen

enum Glow : uint8_t { NONE, HELD, HIT };      // behind notes that are playing
static const uint32_t GLOW[] = {BACK, FAINT, 0x8C5800};

struct Cell {
    char32_t ch = U' ';
    uint8_t colour = AMBER;
    bool bold = false, inverse = false;
    uint8_t glow = NONE;
    uint32_t marks = 0;                       // what else is drawn on it, as one number
    bool operator==(const Cell& o) const {
        return ch == o.ch && colour == o.colour && bold == o.bold && inverse == o.inverse && glow == o.glow && marks == o.marks;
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
        if (data[0] == 0x36 && data[1] == 0x04) { readOld(data); return; }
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

private:
    // The small ones come in an older format: always 8 wide, and with 16-bit characters.
    void readOld(const string& data) {
        auto* raw = reinterpret_cast<const uint8_t*>(data.data());
        const size_t count = raw[2] & 1 ? 512 : 256;
        width = 8;
        stride = 1;
        height = raw[3];
        size_t at = 4 + count * size_t(height), glyph = 0;
        for (bool single = true; glyph < count && at + 1 < data.size(); at += 2) {
            const char32_t c = char32_t(raw[at] | raw[at + 1] << 8);
            if (c == 0xffff) { glyph++; single = true; }
            else if (c == 0xfffe) single = false;                  // characters made of several from here on
            else if (single) glyphs[c].assign(raw + 4 + glyph * size_t(height), raw + 4 + (glyph + 1) * size_t(height));
        }
    }
};

class Screen {
public:
    int cols, rows, cw, ch, ox, oy;
    int scan = -1;                            // height of a bright line across the text, or -1

    Screen()
        : regular("/usr/share/consolefonts/Uni2-Terminus28x14.psf.gz"),
          bold("/usr/share/consolefonts/Uni2-TerminusBold28x14.psf.gz"),
          tiny("/usr/share/consolefonts/Uni2-Terminus16.psf.gz"),
          tinyBold("/usr/share/consolefonts/Uni2-TerminusBold16.psf.gz") {
        int fd = open("/dev/fb0", O_RDWR);
        if (fd < 0) die("/dev/fb0");
        fb_var_screeninfo var{};
        fb_fix_screeninfo fix{};
        ioctl(fd, FBIOGET_VSCREENINFO, &var);
        ioctl(fd, FBIOGET_FSCREENINFO, &fix);
        if (var.bits_per_pixel != 32) die("need a 32-bit screen");
        width = var.xres;
        height = var.yres;
        glassPitch = fix.line_length / 4;
        pitch = width;
        void* map = mmap(nullptr, size_t(fix.line_length) * height, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (map == MAP_FAILED) die("mmap /dev/fb0");
        glass = static_cast<uint32_t*>(map);
        frame.assign(size_t(width) * size_t(height), BACK);
        there = frame;
        pixels = frame.data();
        touched.assign(size_t(height), 1);
        cw = regular.width;
        ch = regular.height;
        cols = width / cw;
        rows = height / ch;
        ox = (width - cols * cw) / 2;
        oy = (height - rows * ch) / 2;
        cells.resize(cols * rows);
        shown.resize(cols * rows);
        marks.resize(cols * rows);
        edge.assign(size_t(height), BACK);
        shownEdge = edge;
    }

    void clear() {
        for (size_t i = 0; i < cells.size(); i++) if (!marks[i].empty()) marks[i].clear();
        std::fill(cells.begin(), cells.end(), Cell{});
        std::fill(edge.begin(), edge.end(), BACK);
    }

    void put(int col, int row, char32_t c, Colour colour, bool isBold = false, bool inverse = false, Glow glow = NONE) {
        if (col < 0 || col >= cols || row < 0 || row >= rows) return;
        cells[row * cols + col] = {c, colour, isBold, inverse, glow};
    }

    void text(int col, int row, const Text& s, Colour colour, bool isBold = false) {
        for (char32_t c : s) put(col++, row, c, colour, isBold);
    }

    Cell& at(int col, int row) { return cells[row * cols + col]; }

    // Drawings on the text, pixel by pixel. They go after it, as put() wipes them.
    // A line behind the letters, seen only from one height to another.
    void wire(double x0, double y0, double x1, double y1, int thick, uint32_t colour, int top, int bottom) {
        const bool flat = std::fabs(x1 - x0) >= std::fabs(y1 - y0);
        if (flat ? x0 > x1 : y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
        const double from = flat ? x0 : y0, to = flat ? x1 : y1, slope = to > from ? (flat ? y1 - y0 : x1 - x0) / (to - from) : 0;
        const int first = flat ? int(from) : std::max(int(from), top), last = flat ? int(to) : std::min(int(to), bottom);
        for (int i = first; i < last; i++) {
            const double middle = (flat ? y0 : x0) + (i + .5 - from) * slope, low = middle - thick / 2.0, high = middle + thick / 2.0;
            for (int j = int(std::floor(low)); j < high; j++) {          // soft at its edges
                const double much = std::min(high, j + 1.0) - std::max(low, double(j));
                const int y = flat ? j : i;
                if (much > .02 && y >= top && y < bottom) mark(flat ? i : j, y, blend(BACK, colour, much), false);
            }
        }
    }
    void box(int x, int y, int w, int h, uint32_t colour) {
        if (x < ox && x + w > 0) for (int j = std::max(y, 0); j < std::min(y + h, height); j++) edge[size_t(j)] = colour;
        for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) mark(i, j, colour, true);
    }
    // Light behind the letters.
    void behind(int x, int y, int w, int h, uint32_t colour) {
        for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) mark(i, j, colour, false);
    }
    void letter(int x, int y, char32_t c, uint32_t colour, bool isBold) {
        const Font& font = isBold ? bold : regular;
        auto it = font.glyphs.find(c);
        if (it == font.glyphs.end()) return;
        for (int j = 0; j < ch; j++) for (int i = 0; i < cw; i++) if (it->second[j * font.stride + i / 8] >> (7 - i % 8) & 1) mark(x + i, y + j, colour, true);
    }

    // Text on a canvas, at a pixel position.
    void text(Canvas& canvas, int x, int y, const Text& s, Colour colour, bool isBold = false) const {
        text(canvas, x, y, s, PALETTE[colour], isBold);
    }
    void text(Canvas& canvas, int x, int y, const Text& s, uint32_t ink, bool isBold = false) const {
        const Font& font = isBold ? bold : regular;
        for (char32_t c : s) {
            auto it = font.glyphs.find(c);
            if (it == font.glyphs.end()) it = font.glyphs.find(U'?');
            for (int j = 0; j < ch; j++)
                for (int i = 0; i < cw; i++)
                    if (it->second[j * font.stride + i / 8] >> (7 - i % 8) & 1) canvas.fill(x + i, y + j, 1, 1, ink);
            x += cw;
        }
    }

    // Letters of 8 x 16, on a canvas or on the text.
    void small(Canvas& canvas, int x, int y, const string& s, uint32_t ink, bool isBold) const {
        write(s, x, y, isBold ? tinyBold : tiny, [&](int i, int j) { canvas.fill(i, j, 1, 1, ink); });
    }
    void small(int x, int y, const string& s, uint32_t ink, bool isBold) {
        write(s, x, y, isBold ? tinyBold : tiny, [&](int i, int j) { mark(i, j, ink, true); });
    }

    // ---- from one picture to the next

    // While a veil is on, it says for every big pixel what is there: the new
    // picture, the one from before, or a colour.
    static constexpr int DOT = 5;
    static constexpr uint32_t NEW = 0xFF000000, OLD = 0xFE000000;
    using Veil = std::function<uint32_t(int i, int j)>;
    void cast(Veil v) { veil = std::move(v); before = there; lifted = false; }
    void lift() { if (veil) { veil = nullptr; lifted = true; } }
    bool veiled() const { return bool(veil); }

    // Everything is drawn in memory first. Here it goes to the glass, whose
    // memory is slow: only what changed, or all of it to repair it.
    void present(bool all) {
        std::vector<uint32_t> row(frame.size() / size_t(height)), dots(row.size() / DOT + 1);
        for (int y = 0; y < height; y++) {
            if (!all && !veil && !lifted && !touched[size_t(y)]) continue;
            touched[size_t(y)] = 0;
            const uint32_t* fresh = pixels + size_t(y) * pitch;
            uint32_t* old = &there[size_t(y) * size_t(width)];
            if (veil) {
                if (y % DOT == 0) for (size_t i = 0; i < dots.size(); i++) dots[i] = veil(int(i), y / DOT);
                const uint32_t* was = &before[size_t(y) * size_t(width)];
                for (int x = 0; x < width; x++) {
                    const uint32_t d = dots[size_t(x / DOT)];
                    row[size_t(x)] = d == NEW ? fresh[x] : d == OLD ? was[x] : d;
                }
                fresh = row.data();
            }
            int from = 0, to = width;
            if (!all) {
                if (memcmp(fresh, old, size_t(width) * 4) == 0) continue;
                while (fresh[from] == old[from]) from++;
                while (fresh[to - 1] == old[to - 1]) to--;
            }
            memcpy(old + from, fresh + from, size_t(to - from) * 4);
            memcpy(glass + size_t(y) * size_t(glassPitch) + from, fresh + from, size_t(to - from) * 4);
        }
        lifted = false;
    }

    // Takes away what was drawn on a piece of the text, to put something over it.
    void wipe(int col, int row, int w, int h) {
        for (int r = std::max(row, 0); r < std::min(row + h, rows); r++)
            for (int c = std::max(col, 0); c < std::min(col + w, cols); c++) {
                marks[size_t(r * cols + c)].clear();
                cells[size_t(r * cols + c)] = Cell{};
            }
    }

    int wide() const { return width; }
    int tall() const { return height; }

    // Shows a canvas as wide as the screen at its top or its bottom. The text
    // grid leaves those lines alone from then on.
    void strip(const Canvas& canvas, int y) {
        const bool top = y == 0;
        (top ? stripTop : stripBottom) = top ? canvas.height : y;
        show(canvas, 0, y, strips[top]);
    }

    // Shows a canvas in place of the text from a row on, until uncover(). There can be two.
    void cover(const Canvas& canvas, int row, int which = 0) {
        Cover& c = covers[which];
        c.from = row;
        c.to = row + canvas.height / ch;
        show(canvas, ox, oy + row * ch, c.was);
    }

    void uncover(int which) {
        Cover& c = covers[which];
        c.was.pixels.clear();
        for (int i = c.from * cols; i < c.to * cols; i++) shown[i].ch = 0;
        if (oy + c.to * ch > stripBottom) strips[0].pixels.clear();        // it was over the buttons too
        c.from = c.to = 0;
    }
    void uncover() { uncover(0); uncover(1); }

    // Draws the cells that changed, or everything when asked to. See present().
    void flush(bool all) {
        int scanRow = scan < 0 ? -1 : scan / ch;
        if (all) {
            std::fill(touched.begin(), touched.end(), 1);
            for (int y = stripTop; y < std::min(height, stripBottom); y++)
                if (y < oy || y >= oy + rows * ch) std::fill_n(pixels + size_t(y) * pitch, width, BACK);
                else {
                    std::fill_n(pixels + size_t(y) * pitch + ox + cols * cw, width - ox - cols * cw, BACK);
                }
        }
        for (int y = stripTop; y < std::min(height, stripBottom); y++)
            if (all || edge[size_t(y)] != shownEdge[size_t(y)]) { std::fill_n(pixels + size_t(y) * pitch, ox, shownEdge[size_t(y)] = edge[size_t(y)]); touched[size_t(y)] = 1; }
        for (int i = 0; i < cols * rows; i++) {
            int row = i / cols;
            if (std::any_of(covers, covers + 2, [&](const Cover& c) { return row >= c.from && row < c.to; })) continue;
            if (oy + row * ch < stripTop || oy + (row + 1) * ch > stripBottom) continue;
            if (!all && cells[i] == shown[i] && row != scanRow && row != shownScanRow) continue;
            draw(i % cols, row, cells[i], marks[i]);
            shown[i] = cells[i];
        }
        shownScanRow = scanRow;
    }

private:
    template <class Dot> static void write(const string& s, int x, int y, const Font& font, const Dot& dot) {
        for (char32_t c : decode(s)) {
            auto it = font.glyphs.find(c);
            if (it == font.glyphs.end()) it = font.glyphs.find(U'?');
            for (int j = 0; j < font.height; j++)
                for (int i = 0; i < font.width; i++) if (it->second[size_t(j * font.stride + i / 8)] >> (7 - i % 8) & 1) dot(x + i, y + j);
            x += font.width;
        }
    }

    struct Mark { uint16_t at; bool over; uint32_t colour; };

    void mark(int x, int y, uint32_t colour, bool over) {
        x -= ox;
        y -= oy;
        if (x < 0 || y < 0 || x >= cols * cw || y >= rows * ch) return;
        const int i = y / ch * cols + x / cw;
        const Mark m{uint16_t(y % ch * cw + x % cw), over, colour};
        marks[i].push_back(m);
        cells[i].marks = ((cells[i].marks ^ m.at ^ colour << 8) * 16777619u) | 1;
    }

    struct Shown { std::vector<uint32_t> pixels; double at = 0; };

    void show(const Canvas& canvas, int left, int top, Shown& was) {
        const size_t w = size_t(canvas.width);
        const bool all = was.pixels.size() != canvas.pixels.size() || now() - was.at > 2;
        if (all) { was.pixels = canvas.pixels; was.at = now(); }
        for (int y = 0; y < canvas.height; y++) {
            const uint32_t* fresh = &canvas.pixels[size_t(y) * w];
            uint32_t* old = &was.pixels[size_t(y) * w];
            size_t from = 0, to = w;
            if (!all) {
                if (memcmp(fresh, old, w * 4) == 0) continue;
                while (fresh[from] == old[from]) from++;
                while (fresh[to - 1] == old[to - 1]) to--;
                memcpy(old + from, fresh + from, (to - from) * 4);
            }
            memcpy(pixels + size_t(top + y) * pitch + left + from, fresh + from, (to - from) * 4);
            touched[size_t(top + y)] = 1;
        }
    }

    void draw(int col, int row, const Cell& cell, const std::vector<Mark>& drawings) {
        const Font& font = cell.bold ? bold : regular;
        auto it = font.glyphs.find(cell.ch);
        if (it == font.glyphs.end()) it = font.glyphs.find(U'?');
        uint32_t ink = PALETTE[cell.colour], paper = GLOW[cell.glow];
        if (cell.inverse) std::swap(ink, paper);
        picture.resize(size_t(cw) * ch);
        for (int y = 0; y < ch; y++) {
            uint32_t* out = &picture[size_t(y) * cw];
            const uint8_t* line = it->second.data() + y * font.stride;
            for (int x = 0; x < cw; x++) out[x] = line[x / 8] >> (7 - x % 8) & 1 ? ink : paper;
        }
        if (cell.marks) for (const Mark& m : drawings) if (m.over || (!cell.inverse && !cell.glow && picture[m.at] == paper)) picture[m.at] = m.colour;
        for (int y = 0; y < ch; y++) {
            uint32_t* out = pixels + size_t(oy + row * ch + y) * pitch + ox + col * cw;
            touched[size_t(oy + row * ch + y)] = 1;
            if (row * ch + y == scan) std::fill_n(out, cw, PALETTE[BRIGHT]);
            else memcpy(out, &picture[size_t(y) * cw], size_t(cw) * 4);
        }
    }

    Font regular, bold, tiny, tinyBold;
    int width, height, pitch, glassPitch, shownScanRow = -1;
    uint32_t *pixels, *glass;                 // the picture in memory, and the screen itself
    std::vector<uint32_t> frame, there, before;      // there: what is on the glass
    std::vector<char> touched;                // the lines that were drawn since then
    Veil veil;
    bool lifted = false;                      // it was there until now
    int stripTop = 0, stripBottom = 1 << 30;  // the text is between these lines
    struct Cover { int from = 0, to = 0; Shown was; } covers[2];
    Shown strips[2];                          // the canvases on the screen
    std::vector<uint32_t> edge, shownEdge;    // left of the text, by height
    std::vector<Cell> cells, shown;
    std::vector<std::vector<Mark>> marks;     // of each cell
    std::vector<uint32_t> picture;            // of one cell
};
