// The fifth view under the code: what is done to everything together, how loud
// that is, and which part makes the others dip.

#pragma once

#include "app.hpp"

inline bool App::globalShown() const {
    Block b;
    return view == GLOBAL_VIEW || (view == PART && globalBlock(b) && line >= b.first && line <= b.last);
}

inline bool App::globalBlock(Block& b) const {
    for (int i = 0; i < int(lines.size()); i++) if (!blank(lines[size_t(i)]) && lines[size_t(i)][0] != U' ' && nameOf(lines[size_t(i)]) == "global") return blockAt(i, b);
    return false;
}

// ---- the dials

// Writes the value into "global", and makes one when there is none. It is heard at once.
inline void App::turnGlobal(int k, double amount) {
    const Knob& knob = GLOBALS[size_t(k)];
    double v = knob.toValue(std::clamp(amount, 0.0, 1.0));
    if (knob.low < 0) v = std::fabs(v) < .5 ? 0 : std::round(v * 10) / 10;      // the middle is easy to find
    const Text value = knob.format(v);
    Block b;
    if (!globalBlock(b)) {
        const Shape::Unit* after = nullptr;    // under the tempo and the scale
        for (const Shape::Unit& u : shape().units) {
            const string name = nameOf(lines[size_t(u.first)]);
            if (name != "tempo" && name != "scale") break;
            after = &u;
        }
        putAfter(after, {U"global", U"  " + knob.names[0] + U" " + value});
    } else {
        const Setting s = find(b, knob);
        KnobText t;
        if (s.present && !s.number) {
            if (findKnob(plain(lines[size_t(s.line)]), t) && t.wrong.empty()) turnKnob(t.knob, t.range.place(v));
            return;
        }
        if (s.number) {
            Text& l = lines[size_t(s.line)];
            if (l.substr(size_t(s.from), size_t(s.to - s.from)) == value) return;
            l.replace(size_t(s.from), size_t(s.to - s.from), value);
            if (line == s.line && col > s.from) col = s.from + int(value.size());
        } else {
            lines.insert(lines.begin() + b.last + 1, Text(indentOf(b), U' ') + knob.names[0] + U" " + value);
            if (line > b.last) line++;
        }
    }
    changed = now();
    if (globalBlock(b) && started) evaluate(dialed = blockText(b), true);
}

// ---- how long the dip is

// Where that is written: the part that leads, and "release" under its line.
inline bool App::dipLine(Dip& d) const {
    for (const Shape::Unit* u : shape().all(Shape::PART)) {
        const std::vector<Text> code = codeOf(*u);
        const int at = sidechainLine(code, true);
        if (at < 0) continue;
        d.unit = *u;
        d.control = at;
        const size_t indent = code[size_t(at)].find_first_not_of(U' ');
        for (size_t i = size_t(at) + 1; i < code.size() && !blank(code[i]) && code[i].find_first_not_of(U' ') > indent; i++) {
            string l = plain(code[i]);
            l.resize(Compiler::comment(l));
            const size_t from = l.find_first_not_of(' ');
            if (from == string::npos || l.compare(from, 8, "release ") != 0) continue;
            const size_t a = l.find_first_not_of(' ', from + 8), b = l.find_last_not_of(' ') + 1;
            if (a == string::npos) continue;
            d.set.present = true;
            d.set.line = u->first + int(i);
            d.set.from = int(a);
            d.set.to = int(b);
            char* end = nullptr;
            const string value = l.substr(a, b - a);
            d.set.value = strtod(value.c_str(), &end);
            d.set.number = !*end;
            break;
        }
        return true;
    }
    return false;
}

inline void App::turnDip(double amount) {
    Dip d;
    if (!dipLine(d)) return;
    const double v = std::round(DIP_LENGTH.toValue(std::clamp(amount, 0.0, 1.0)) * 100) / 100;
    if (d.set.present && !d.set.number) {
        KnobText t;
        if (findKnob(plain(lines[size_t(d.set.line)]), t) && t.wrong.empty()) turnKnob(t.knob, t.range.place(v));
        return;
    }
    const Text value = decode(writeNumber(v)), before = blockText({d.unit.first, d.unit.last});
    int last = d.unit.last;
    if (d.set.present) {
        Text& l = lines[size_t(d.set.line)];
        if (l.substr(size_t(d.set.from), size_t(d.set.to - d.set.from)) == value) return;
        l.replace(size_t(d.set.from), size_t(d.set.to - d.set.from), value);
        if (line == d.set.line && col > d.set.from) col = d.set.from + int(value.size());
    } else {
        const int at = d.unit.first + d.control;
        const size_t indent = lines[size_t(at)].find_first_not_of(U' ');
        lines.insert(lines.begin() + at + 1, Text(indent + 2, U' ') + U"release " + value);
        if (line > at) line++;
        last++;
    }
    changed = now();
    follows(before, blockText({d.unit.first, last}));
}

// ---- who makes the others dip

// This part from now on, and no other. A second time: nobody. Parts with notes
// or chords get a line that says how far they dip, unless they have one.
inline void App::lead(const string& part) {
    const Shape::Unit* u = shape().find(Shape::PART, part);
    if (!u) return;
    remember('x');
    anchor.line = -1;
    const bool stop = sidechainLine(codeOf(*u), true) >= 0;
    std::vector<string> names, dips;
    for (const Shape::Unit* p : shape().all(Shape::PART)) names.push_back(p->name);
    for (const string& name : names) {
        const Shape::Unit unit = *shape().find(Shape::PART, name);
        const std::vector<Text> was = codeOf(unit);
        std::vector<Text> code = withoutSidechain(was, true);
        if (!stop && name == part) code = withSidechain(withoutSidechain(code, false), U"control");
        else if (!stop && sidechainLine(code, false, true) < 0 && isMelody(code)) { code = withSidechain(code, U".5"); dips.push_back(name); }
        if (code == was) continue;
        const Text before = blockText({unit.first, unit.last});
        writeUnit(unit, code);
        Block b;
        if (blockAt(unit.first, b)) follows(before, blockText(b));
    }
    if (stop) say(U"no part dips any more");
    else if (dips.empty()) say(decode(part) + U" makes the parts with a sidechain dip");
    else {
        string all;
        for (const string& d : dips) all += (all.empty() ? "" : ", ") + d;
        say(decode(all + (dips.size() > 1 ? " dip" : " dips") + " when " + part + " plays"));
    }
}

// Somebody wrote "sidechain control" and ran it: the same as with a tap.
inline void App::noticeLead(const string& part, const Text& before) {
    const Shape::Unit* u = shape().find(Shape::PART, part);
    if (!u || sidechainLine(codeOf(*u), true) < 0 || before.find(U"sidechain control") != Text::npos) return;
    bool others = false, dips = false;
    for (const Shape::Unit* p : shape().all(Shape::PART)) {
        if (p->name == part) continue;
        others = others || sidechainLine(codeOf(*p), true) >= 0;
        dips = dips || sidechainLine(codeOf(*p), false) >= 0;
    }
    if (!others && dips) return;               // it is all there
    std::vector<string> names;
    for (const Shape::Unit* p : shape().all(Shape::PART)) if (p->name != part) names.push_back(p->name);
    remember('x');
    string all;
    for (const string& name : names) {
        const Shape::Unit other = *shape().find(Shape::PART, name);
        const std::vector<Text> was = codeOf(other);
        std::vector<Text> code = withoutSidechain(was, true);
        if (!dips && sidechainLine(code, false, true) < 0 && isMelody(code)) { code = withSidechain(code, U".5"); all += (all.empty() ? "" : ", ") + name; }
        if (code == was) continue;
        const Text old = blockText({other.first, other.last});
        writeUnit(other, code);
        Block b;
        if (blockAt(other.first, b)) follows(old, blockText(b));
    }
    if (!all.empty()) say(decode(all + (all.find(',') == string::npos ? " now has a sidechain line, and dips with " : " now have a sidechain line, and dip with ") + part));
}

// The names of the parts, right of the picture.
inline std::vector<App::Lead> App::leads() const {
    std::vector<Lead> all;
    const int left = screen.ox + (LEFT + 33) * screen.cw, right = screen.ox + (screen.cols - LEFT) * screen.cw, top = screen.oy + (knobTop() + 5) * screen.ch + 18;
    int x = left, y = top;
    for (const Shape::Unit* u : shape().all(Shape::PART)) {
        const int w = 8 * int(u->name.size()) + 14;
        if (x + w > right) { x = left; y += 32; }
        if (y > top + 40 || x + w > right) break;
        const std::vector<Text> code = codeOf(*u);
        all.push_back({u->name, x, y, w, sidechainLine(code, true) >= 0, sidechainLine(code, false) >= 0});
        x += w + 6;
    }
    return all;
}

inline void App::touchGlobal(int row, int column) {
    if (row < knobTop() + 5) {
        const int k = std::clamp((column - LEFT) / 14, 0, 3);
        const Knob& knob = GLOBALS[size_t(k)];
        Block b;
        const Setting s = globalBlock(b) ? find(b, knob) : Setting{};
        double v = s.number ? s.value : knob.preset;
        KnobText t;
        if (s.present && !s.number) {
            if (!findKnob(plain(lines[size_t(s.line)]), t) || !t.wrong.empty()) return;
            v = t.range.value(knobs.at(t.knob));
        }
        dragKnob = int(KNOBS.size()) + k;
        dragAmount = knob.toAmount(v);
        return;
    }
    finger.ours = false;
    if (column < LEFT + 19) { over = false; return; }
    if (column < LEFT + 32) {
        Dip d;
        if (!dipLine(d)) { say(U"tap the part first that makes the others dip"); return; }
        double v = d.set.number ? d.set.value : DIP_LENGTH.preset;
        KnobText t;
        if (d.set.present && !d.set.number) {
            if (!findKnob(plain(lines[size_t(d.set.line)]), t) || !t.wrong.empty()) return;
            v = t.range.value(knobs.at(t.knob));
        }
        finger.ours = true;
        dragKnob = DIP;
        dragAmount = DIP_LENGTH.toAmount(v);
        return;
    }
    for (const Lead& l : leads())
        if (finger.x >= l.x - 3 && finger.x < l.x + l.w + 3 && finger.y >= l.y - 4 && finger.y < l.y + 32) { lead(l.part); return; }
}

// ---- how loud it is

inline void App::hearLoudness(float peak, float taken, float dip) {
    squeezed = taken;
    dipping = dip;
    if (playing.empty() || player.state() != Player::PLAYING) return;
    const int all = int(loud.size()), step = int(std::fmod(player.bar(), LOUD_BARS) * LOUD_STEPS) % all;
    if (step == loudStep) loud[size_t(step)] = std::max(loud[size_t(step)], peak);
    else for (int i = 0; loudStep != step && i < 8; i++) loud[size_t(loudStep = (loudStep + 1) % all)] = peak;     // it is not asked at every step
    loudStep = step;
    if (peak > 1) over = true;
}

// ---- drawing

inline void App::drawGlobal() {
    const int top = knobTop();
    Block b;
    const bool there = globalBlock(b);
    for (int k = 0; k < 4; k++) {
        const Knob& knob = GLOBALS[size_t(k)];
        const Setting s = there ? find(b, knob) : Setting{};
        const int c = LEFT + k * 14, r = top + 2;
        double v = s.number ? s.value : knob.preset;
        KnobText t;
        const bool turned = s.present && !s.number && findKnob(plain(lines[size_t(s.line)]), t) && t.wrong.empty();
        if (turned) v = t.range.value(knobs.at(t.knob));
        screen.text(c, r, knob.label, s.present ? AMBER : DIM);
        const Text value = !s.present ? U"" : decode(writeNumber(turned ? std::round(v * 100) / 100 : v));
        if (Text(knob.label).size() + value.size() < size_t(BAR)) screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
        else screen.small(screen.ox + (c + BAR) * screen.cw - 8 * int(value.size()), screen.oy + r * screen.ch + 8, encode(value), PALETTE[BRIGHT], true);
        if (!s.present) { drawNoDial(c, r); continue; }
        char what[16] = "";
        if (k == 0 && squeezed >= .5f && listening()) snprintf(what, sizeof what, "-%.0f DB", double(squeezed));
        drawDial(c, r, knob.toAmount(v), knob.low < 0, AMBER, shortNumber(knob.low), what, shortNumber(knob.high));
    }

    // The last bars from left to right, with a line at the most that fits
    const int x = screen.ox + LEFT * screen.cw, y = screen.oy + (top + 5) * screen.ch + 14, w = int(loud.size()) * 2, h = 58;
    auto high = [&](double v) { return int(std::clamp((20 * std::log10(std::max(v, 1e-4)) + 30) / 36, 0.0, 1.0) * h); };
    const int limit = high(1);
    for (int i = 0; i <= LOUD_BARS; i++) screen.box(x + i * w / LOUD_BARS, y, 1, h, i % LOUD_BARS ? FAINT : PALETTE[DIM]);
    for (size_t i = 0; i < loud.size(); i++) {
        const int up = high(double(loud[i])), sx = x + int(i) * 2;
        if (up > 0) screen.box(sx, y + h - std::min(up, limit), 2, std::min(up, limit), PALETTE[int(i) == loudStep ? BRIGHT : AMBER]);
        if (up > limit) screen.box(sx, y + h - up, 2, up - limit, PALETTE[ORANGE]);
    }
    for (int i = 0; i < w; i += 6) screen.box(x + i, y + h - limit - 1, 3, 1, PALETTE[BRIGHT]);
    screen.small(x, y - 16, "LOUDNESS, 4 BARS", PALETTE[DIM], false);
    const string lamp = "TOO LOUD";
    const int lx = x + w - 8 * int(lamp.size()) - 8;
    if (over) screen.box(lx, y - 18, 8 * int(lamp.size()) + 8, 17, PALETTE[ORANGE]);
    screen.small(lx + 4, y - 16, over ? lamp : "FITS", over ? BACK : PALETTE[DIM], over);

    // How long the dip is, or an empty place for it
    {
        const int c = LEFT + 20, r = top + 5;
        Dip d;
        const bool leads = dipLine(d);
        double v = d.set.number ? d.set.value : DIP_LENGTH.preset;
        KnobText t;
        bool known = leads && (!d.set.present || d.set.number);
        if (leads && !known && findKnob(plain(lines[size_t(d.set.line)]), t) && t.wrong.empty()) { v = t.range.value(knobs.at(t.knob)); known = true; }
        screen.text(c, r, DIP_LENGTH.label, leads ? AMBER : DIM);
        if (!known) drawNoDial(c, r);
        else {
            const Text value = decode(writeNumber(std::round(v * 100) / 100));
            screen.text(c + BAR - int(value.size()), r, value, BRIGHT);
            drawDial(c, r, DIP_LENGTH.toAmount(v), false, AMBER, "", "DIP, SECONDS", "");
        }
    }

    const int left = screen.ox + (LEFT + 33) * screen.cw;
    const std::vector<Lead> all = leads();
    const bool any = std::any_of(all.begin(), all.end(), [](const Lead& l) { return l.leads; });
    screen.small(left, y - 16, all.empty() ? "" : any ? "THE OTHERS DIP WITH" : "SIDECHAIN: TAP THE KICK", PALETTE[DIM], false);
    for (const Lead& l : all) {
        const uint32_t edge = PALETTE[l.dips ? AMBER : DIM];
        if (l.leads) screen.box(l.x, l.y, l.w, 26, PALETTE[AMBER]);
        else {
            screen.box(l.x, l.y, l.w, 1, edge);
            screen.box(l.x, l.y + 25, l.w, 1, edge);
            screen.box(l.x, l.y, 1, 26, edge);
            screen.box(l.x + l.w - 1, l.y, 1, 26, edge);
            const int down = l.dips && any && listening() ? int(std::clamp(double(dipping), 0.0, 1.0) * 22) : 0;
            if (down) screen.box(l.x + 2, l.y + 2, l.w - 4, down, PALETTE[DIM]);        // pushed down from above
        }
        screen.small(l.x + 7, l.y + 6, l.part, l.leads ? BACK : PALETTE[l.dips ? BRIGHT : DIM], l.leads);
    }
}
