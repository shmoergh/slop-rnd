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

    int wide() const { return width; }
    int tall() const { return height; }

    // Shows a canvas as wide as the screen at its top or its bottom. The text
    // grid leaves those lines alone from then on.
    void strip(const Canvas& canvas, int y) {
        const bool top = y == 0;
        (top ? stripTop : stripBottom) = top ? canvas.height : y;
        show(canvas, 0, y, strips[top]);
    }

    // Shows a canvas in place of the text from a row on, until uncover().
    void cover(const Canvas& canvas, int row) {
        coverFrom = row;
        coverTo = row + canvas.height / ch;
        show(canvas, ox, oy + row * ch, covered);
    }

    void uncover() {
        covered.pixels.clear();
        for (int i = coverFrom * cols; i < coverTo * cols; i++) shown[i].ch = 0;
        coverFrom = coverTo = 0;
    }

    // Draws the cells that changed, or everything when asked to.
    void flush(bool all) {
        int scanRow = scan < 0 ? -1 : scan / ch;
        if (all) {
            for (int y = stripTop; y < std::min(height, stripBottom); y++)
                if (y < oy || y >= oy + rows * ch) std::fill_n(pixels + size_t(y) * pitch, width, BACK);
                else {
                    std::fill_n(pixels + size_t(y) * pitch, ox, BACK);
                    std::fill_n(pixels + size_t(y) * pitch + ox + cols * cw, width - ox - cols * cw, BACK);
                }
        }
        for (int i = 0; i < cols * rows; i++) {
            int row = i / cols;
            if (row >= coverFrom && row < coverTo) continue;
            if (oy + row * ch < stripTop || oy + (row + 1) * ch > stripBottom) continue;
            if (!all && cells[i] == shown[i] && row != scanRow && row != shownScanRow) continue;
            draw(i % cols, row, cells[i]);
            shown[i] = cells[i];
        }
        shownScanRow = scanRow;
    }

private:
    struct Shown { std::vector<uint32_t> pixels; double at = 0; };

    // The screen's memory is slow, so only what changed goes there.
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
        }
    }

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
    int stripTop = 0, stripBottom = 1 << 30;  // the text is between these lines
    Shown covered, strips[2];                 // the canvases on the screen
    std::vector<Cell> cells, shown;
};
