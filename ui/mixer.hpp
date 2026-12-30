// The mixer under the code: for every part a fader, how loud it is, mute and solo.

#pragma once

#include "app.hpp"

inline std::vector<App::Fader> App::faders() const {
    std::vector<Fader> all;
    const auto parts = shape().all(Shape::PART);
    const int n = std::min(int(parts.size()), FADERS), left = screen.ox + LEFT * screen.cw, wide = (screen.cols - 2 * LEFT) * screen.cw;
    for (int i = 0; i < n; i++) {
        const int w = std::min(wide / n, 92);
        all.push_back({parts[size_t(i)]->name, parts[size_t(i)]->first, left + i * w, w});
    }
    return all;
}

// Where the fader stands, also when a knob moves it.
inline double App::loudness(const Loudness& l, const std::vector<Text>& code) const {
    KnobText t;
    if (l.kind == Loudness::KNOB && findKnob(plain(code[size_t(l.line)]), t)) return t.range.value(knobs.at(t.knob));
    return l.value;
}

static constexpr int FADER_Y = 22, FADER_H = 100, FADER_VALUE = 128, FADER_BUTTONS = 148, FADER_BUTTON = 26;

inline void App::touchMixer() {
    finger.ours = false;
    for (const Fader& f : faders()) {
        if (finger.x < f.x || finger.x >= f.x + f.w) continue;
        if (finger.y >= fadersTop() + FADER_BUTTONS - 5) {
            auto it = playing.find(f.part);
            if (it == playing.end() || player.state() == Player::STOPPED) say(decode(f.part) + U" does not play now");
            else if (finger.x < f.x + f.w / 2) toggle(f.line);
            else solo(f.part);
            return;
        }
        const Shape::Unit* u = shape().find(Shape::PART, f.part);
        const std::vector<Text> code = codeOf(*u);
        finger.ours = true;
        dragKnob = MIX;
        mixed = f.part;
        mixFrom = -1;
        mixStart = std::clamp(loudness(loudnessOf(code), code), 0.0, LOUDEST);
        mixWas = blockText({u->first, u->last});
        return;
    }
}

// The fader goes with the finger, and "gain" in the code with the fader.
inline void App::turnMix() {
    const Shape::Unit* found = shape().find(Shape::PART, mixed);
    if (!found) return;
    if (mixFrom < 0) mixFrom = finger.y;       // it does not jump when the finger starts to move
    const Shape::Unit u = *found;
    const std::vector<Text> code = codeOf(u);
    const Loudness is = loudnessOf(code);
    const double v = std::round(std::clamp(mixStart + (mixFrom - finger.y) * LOUDEST / FADER_H, 0.0, LOUDEST) * 100) / 100;
    KnobText t;
    if (is.kind == Loudness::KNOB) {
        if (findKnob(plain(code[size_t(is.line)]), t)) turnKnob(t.knob, t.range.place(v));
        return;
    }
    if (is.kind == Loudness::NUMBER && std::fabs(is.value - v) < .001) return;
    int added;
    const std::vector<Text> fresh = withLoudness(code, v, added);
    for (int i = 0; i < int(code.size()); i++) {        // the cursor stays in its place
        const Text& now = fresh[size_t(i + (added >= 0 && i >= added))];
        if (line == u.first + i && now != code[size_t(i)] && col > int(is.from)) col = int(now.size());
        lines[size_t(u.first + i)] = now;
    }
    if (added >= 0) {
        lines.insert(lines.begin() + u.first + added, fresh[size_t(added)]);
        if (line >= u.first + added) line++;
    }
    changed = now();
    if (now() - mixRun > .04) runMix();
}

// Not at every step of the finger, but always the last one.
inline void App::runMix() {
    Block b;
    const Shape::Unit* u = shape().find(Shape::PART, mixed);
    if (!u || !blockAt(u->first, b) || blockText(b) == mixWas) return;
    mixRun = now();
    const Text before = mixWas;
    follows(before, mixWas = blockText(b));
}

inline void App::drawMixer() {
    const int top = fadersTop();
    const std::vector<Fader> all = faders();
    auto fill = [this](int x, int y, int w, int h, uint32_t c) { screen.box(x, y, w, h, c); };
    if (all.empty()) { screen.text(LEFT, knobTop() + 3, U"every part gets a fader here", AMBER); return; }
    for (int db : {0, -12, -24, -48}) {
        const string s = std::to_string(db);
        screen.small(all[0].x - 2 - 8 * int(s.size()) + 8, top + FADER_Y + FADER_H - int(std::lround(std::pow(10, db / 80.0) / LOUDEST * FADER_H)) - 8, s, PALETTE[DIM], false);
    }
    for (const Fader& f : all) {
        const Shape::Unit* u = shape().find(Shape::PART, f.part);
        const std::vector<Text> code = codeOf(*u);
        const Loudness is = loudnessOf(code);
        const double value = loudness(is, code);
        auto it = playing.find(f.part);
        const bool on = it != playing.end() && player.state() != Player::STOPPED, muted = on && it->second, held = dragKnob == MIX && mixed == f.part;
        const int middle = f.x + f.w / 2 - 6;
        // A long name keeps its end, where the numbers are
        const size_t fits = size_t((f.w - 4) / 8);
        const string name = f.part.size() <= fits ? f.part : f.part.substr(0, fits - 2) + f.part.substr(f.part.size() - 2);
        screen.small(f.x + f.w / 2 - 4 * int(name.size()), top, name, PALETTE[on && !muted ? BRIGHT : DIM], on && !muted);

        // The fader, with a mark at 0 dB, where a part is as loud as it was made, and shorter ones below
        const int y = top + FADER_Y, at = y + FADER_H - int(std::lround(std::clamp(value / LOUDEST, 0.0, 1.0) * rise(int(&f - all.data())) * FADER_H)), one = y + FADER_H - int(FADER_H / LOUDEST);
        fill(middle - 9, one, 20, 1, PALETTE[DIM]);
        for (int db : {-12, -24, -48}) fill(middle - 6, y + FADER_H - int(std::lround(std::pow(10, db / 80.0) / LOUDEST * FADER_H)), 14, 1, FAINT);
        fill(middle, y, 2, FADER_H, FAINT);
        fill(middle, at, 2, y + FADER_H - at, PALETTE[on && !muted ? AMBER : DIM]);
        fill(middle - 10, at - 4, 22, 9, PALETTE[held ? BRIGHT : on && !muted ? AMBER : DIM]);
        fill(middle - 10, at, 22, 1, BACK);

        // How loud it is, up to the most that fits
        const int orbit = player.orbit(f.part), steps = 20;
        const double loud = on && !muted && orbit >= 0 && orbit < 12 && player.state() == Player::PLAYING ? 20 * std::log10(std::max(double(levels[size_t(orbit)]), 1e-5)) : -100;
        const int lit = int(std::lround(std::clamp((loud + 42) / 42, 0.0, 1.0) * steps));
        for (int k = 0; k < steps; k++) fill(middle + 16, y + FADER_H - 5 * (k + 1) + 1, 6, 4, k >= lit ? FAINT : PALETTE[k >= steps - 3 ? BRIGHT : AMBER]);

        const string number = (is.factor || is.kind == Loudness::PATTERN ? "*" : "") + decibels(std::round(value * 100) / 100);
        screen.small(f.x + f.w / 2 - 4 * int(number.size()), top + FADER_VALUE, number, PALETTE[is.kind == Loudness::NONE ? DIM : BRIGHT], held);

        const int w = std::min((f.w - 6) / 2, 36), left = f.x + f.w / 2 - w - 1;
        const bool pressed[] = {on && quieted(f.part), on && alone(f.part)};
        for (int k = 0; k < 2; k++) {
            const int x = left + k * (w + 2), by = top + FADER_BUTTONS;
            if (pressed[k]) fill(x, by, w, FADER_BUTTON, PALETTE[k ? BRIGHT : AMBER]);
            else {
                const uint32_t edge = on ? PALETTE[DIM] : FAINT;
                fill(x, by, w, 1, edge);
                fill(x, by + FADER_BUTTON - 1, w, 1, edge);
                fill(x, by, 1, FADER_BUTTON, edge);
                fill(x + w - 1, by, 1, FADER_BUTTON, edge);
            }
            screen.small(x + w / 2 - 4, by + 5, k ? "S" : "M", pressed[k] ? BACK : PALETTE[on ? AMBER : DIM], pressed[k]);
        }
    }
}
