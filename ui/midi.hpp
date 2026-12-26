// The knobs of USB MIDI controllers.

#pragma once

#include <cstddef>
#include <cstdint>

// Picks the turned knobs out of what a controller sends, byte by byte.
class MidiReader {
public:
    int control = 0;                           // channel * 128 + number
    double place = 0;                          // 0 to 1

    // True when a knob has moved: look at control and place.
    bool read(uint8_t b) {
        if (b >= 0xF8) return false;           // clock and such, in between anything
        if (b >= 0x80) { status = b < 0xF0 ? b : 0; have = false; return false; }
        if (!status) return false;
        const int kind = status & 0xF0;
        if (kind == 0xC0 || kind == 0xD0) return false;        // those have one byte
        if (!have) { first = b; have = true; return false; }
        have = false;
        // Pedals (64 to 69) and orders such as "all notes off" are not knobs.
        if (kind != 0xB0 || (first >= 64 && first <= 69) || first >= 120) return false;
        control = (status & 15) * 128 + first;
        place = b / 127.0;
        return true;
    }

private:
    uint8_t status = 0, first = 0;
    bool have = false;
};
