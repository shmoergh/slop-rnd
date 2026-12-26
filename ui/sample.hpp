// Samples: which there are, and what is in one, to draw it as a landscape.

#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <dirent.h>

inline std::string sampleFolder() { return std::string(getenv("HOME")) + "/.local/share/SuperCollider/downloaded-quarks/Dirt-Samples/"; }

// The files of a folder, numbered like SuperDirt does.
inline const std::vector<std::string>& sampleFiles(const std::string& name) {
    static std::map<std::string, std::vector<std::string>> known;
    auto it = known.find(name);
    if (it != known.end()) return it->second;
    std::vector<std::string>& files = known[name];
    DIR* dir = opendir((sampleFolder() + name).c_str());
    while (dirent* e = dir ? readdir(dir) : nullptr) {
        std::string file = e->d_name, end = file.size() > 4 ? file.substr(file.size() - 4) : "";
        for (char& c : end) c = char(tolower(c));
        if (end == ".wav") files.push_back(file);
    }
    if (dir) closedir(dir);
    std::sort(files.begin(), files.end());
    return files;
}

struct Wave {
    double rate = 0, seconds = 0;
    std::vector<float> signal;                 // one channel, only when asked for
};

inline Wave readWave(const std::string& path, bool all) {
    Wave w;
    std::ifstream in(path, std::ios::binary);
    char head[12];
    in.read(head, 12);
    uint16_t format = 1, channels = 1, block = 2, bits = 16;
    uint32_t rate = 0;
    for (char chunk[8]; in.read(chunk, 8);) {
        uint32_t size;
        memcpy(&size, chunk + 4, 4);
        if (memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            char f[16];
            in.read(f, 16);
            memcpy(&format, f, 2);
            memcpy(&channels, f + 2, 2);
            memcpy(&rate, f + 4, 4);
            memcpy(&block, f + 12, 2);
            memcpy(&bits, f + 14, 2);
            in.seekg(std::streamoff(size) - 16 + size % 2, std::ios::cur);
            continue;
        }
        if (memcmp(chunk, "data", 4) != 0) { in.seekg(std::streamoff(size) + size % 2, std::ios::cur); continue; }
        if (!rate || !block || !channels) break;
        const std::streamoff from = in.tellg();                // some files say they are longer than they are
        in.seekg(0, std::ios::end);
        const size_t frames = size_t(std::min<std::streamoff>(size, in.tellg() - from)) / block;
        w.rate = rate;
        w.seconds = double(frames) / rate;
        if (!all) break;
        in.seekg(from);
        const size_t count = std::min<size_t>(frames, size_t(rate) * 60), wide = block / channels;
        std::vector<char> raw(count * block);
        in.read(raw.data(), std::streamsize(raw.size()));
        w.signal.resize(count);
        for (size_t i = 0; i < count; i++) {
            float sum = 0;
            for (size_t c = 0; c < channels; c++) {
                const char* p = &raw[i * block + c * wide];
                if (wide == 1) sum += (float(uint8_t(*p)) - 128) / 128;
                else if (wide == 2) { int16_t v; memcpy(&v, p, 2); sum += v / 32768.f; }
                else if (wide == 3) sum += float(int32_t(uint32_t(uint8_t(p[0])) << 8 | uint32_t(uint8_t(p[1])) << 16 | uint32_t(uint8_t(p[2])) << 24)) / 2147483648.f;
                else if (wide == 4 && bits == 32 && format != 1) { float v; memcpy(&v, p, 4); sum += std::isfinite(v) ? v : 0; }
                else if (wide == 4) { int32_t v; memcpy(&v, p, 4); sum += float(v) / 2147483648.f; }
            }
            w.signal[i] = sum / channels;
        }
        break;
    }
    return w;
}

// A sample as a landscape: time from left to right, low notes in front.
struct Landscape {
    static constexpr int COLUMNS = 370, ROWS = 22;
    double seconds = 0, top = 14000;           // top: the highest note, the lowest is LOW
    static constexpr double LOW = 50;
    std::vector<float> heights = std::vector<float>(size_t(COLUMNS * ROWS));   // 0 to 1, row by row
    std::vector<float> peaks = std::vector<float>(size_t(COLUMNS));            // the loudness

    float peak(double u) const { return peaks[size_t(std::clamp(int(u * COLUMNS), 0, COLUMNS - 1))]; }
    float at(int column, int row) const { return heights[size_t(row * COLUMNS + column)]; }

    static Landscape of(const Wave& w) {
        Landscape l;
        l.seconds = w.seconds;
        const size_t n = w.signal.size();
        if (!n) return l;
        size_t size = 256;
        while (size < 2048 && size < n / COLUMNS * 2) size *= 2;
        std::vector<std::complex<float>> f(size);
        float highest = 1e-6f, loudest = 1e-6f;
        const double low = LOW, top = l.top = std::min(14000.0, w.rate * .45);
        for (int c = 0; c < COLUMNS; c++) {
            const size_t from = n * size_t(c) / COLUMNS, to = std::max(from + 1, n * size_t(c + 1) / COLUMNS);
            for (size_t i = from; i < to && i < n; i++) l.peaks[size_t(c)] = std::max(l.peaks[size_t(c)], std::fabs(w.signal[i]));
            loudest = std::max(loudest, l.peaks[size_t(c)]);
            for (size_t i = 0; i < size; i++) {
                const float window = .5f - .5f * std::cos(2 * float(M_PI) * float(i) / float(size));
                f[i] = from + i < n ? w.signal[from + i] * window : 0;
            }
            transform(f);
            for (int r = 0; r < ROWS; r++) {
                auto bin = [&](int row) { return low * std::pow(top / low, double(row) / ROWS) * double(size) / w.rate; };
                const size_t a = std::max<size_t>(1, size_t(bin(r))), b = std::min(size / 2, std::max(a + 1, size_t(bin(r + 1))));
                float most = 0;
                for (size_t i = a; i < b; i++) most = std::max(most, std::abs(f[i]));
                l.heights[size_t(r * COLUMNS + c)] = most;
                highest = std::max(highest, most);
            }
        }
        for (float& h : l.heights) h = std::pow(std::clamp(1 + std::log10(h / highest + 1e-9f) / 2.5f, 0.f, 1.f), 2.f);
        for (float& p : l.peaks) p /= loudest;
        return l;
    }

private:
    static void transform(std::vector<std::complex<float>>& f) {
        const size_t n = f.size();
        for (size_t i = 1, j = 0; i < n; i++) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(f[i], f[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            const std::complex<float> step = std::polar(1.f, -2 * float(M_PI) / float(len));
            for (size_t i = 0; i < n; i += len) {
                std::complex<float> turn = 1;
                for (size_t k = 0; k < len / 2; k++, turn *= step) {
                    const std::complex<float> a = f[i + k], b = f[i + k + len / 2] * turn;
                    f[i + k] = a + b;
                    f[i + k + len / 2] = a - b;
                }
            }
        }
    }
};
