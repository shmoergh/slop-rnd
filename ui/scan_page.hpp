// The scanner: a sample as a landscape, to try and cut.

#pragma once

#include "app.hpp"

// ---- the scanner: a sample as a landscape

// The sample module that it is about.
inline const Module* App::sampleModule() const {
    const Module* m = patch.find(selected);
    if (m && m->kind->word == "sample") return m;
    for (const Module& other : patch.modules) if (other.kind->word == "sample") return &other;
    return nullptr;
}

inline bool App::inUse() const {
    const Module* m = sampleModule();
    const int count = std::max(countOf(look.name), 1);
    return m && m->dials[0].choice == look.name && int(m->dials[1].value) % count == look.n;
}

inline void App::lookAtModule() {
    const Module* m = sampleModule();
    if (m && countOf(m->dials[0].choice)) look = {m->dials[0].choice, int(m->dials[1].value) % countOf(m->dials[0].choice)};
    else if (look.name.empty() && !sampleNames().empty()) look = {countOf("breaks125") ? "breaks125" : sampleNames()[0], 0};
    picked = -1;
    Block b;
    const string part = playingPart();
    if (findPart(part, b)) if (int n = readSteps(b).pieces) pieces = n;
}

inline const Landscape& App::landscape() {
    const string id = look.name + ":" + std::to_string(look.n);
    auto it = landscapes.find(id);
    if (it != landscapes.end()) return it->second;
    if (landscapes.size() > 60) landscapes.clear();
    const auto& files = sampleFiles(look.name);
    return landscapes[id] = files.empty() ? Landscape{} : Landscape::of(readWave(sampleFolder() + look.name + "/" + files[size_t(look.n)], true));
}

// Plays the sample as it is in the file, or a piece of it.
inline void App::tryOut(double from, double to) {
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

inline void App::tryPiece(int k) {
    const double from = pieceFrom(), size = (pieceTo() - from) / pieces;
    tryOut(from + k * size, from + (k + 1) * size);
}

// The part that plays this sound: the one at the cursor, or the first.
inline string App::playingPart() const {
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

inline App::Steps App::readSteps(const Block& b) const {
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

inline Text App::writeSteps(int pieces, std::vector<int> all) {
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

inline void App::runPart(const string& part) {
    Block b;
    if (started && playing.count(part) && findPart(part, b)) evaluate(blockText(b));
}

// Adds a part at the end and returns its name.
inline string App::newPart(const string& wanted, const string& sound) {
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

inline void App::setStep(int i) {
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
            if (OWN.count(word)) { say(decode(part) + U" has its rhythm from " + decode(word)); forget(); return; }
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
inline void App::cutInto(int n) {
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
inline void App::useLook() {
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

inline void App::scanFinger(int row, int column) {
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

inline int App::indexOf(int list) const {
    if (list) return look.n;
    const auto& all = sampleNames();
    return int(std::lower_bound(all.begin(), all.end(), look.name) - all.begin());
}

// Goes some steps through the folders, or through the samples of this one.
inline void App::step(const Pick& from, int list, int by, bool aloud) {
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

inline void App::scanName(int row, int column) {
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

inline ScanView App::scanView() {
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
            if (!s.byHand && l.end > drawn) padAt[place] = drawn;
            const int piece = atoi(plain(lines[at]).substr(size_t(s.words[k].first), size_t(s.words[k].second - s.words[k].first)).c_str());
            from = double(piece % s.pieces) / s.pieces;
            to = from + 1. / s.pieces;
        }
        const double head = v.from + from * (v.to - v.from) + (drawn - l.start) / seconds;
        if (head < v.from + to * (v.to - v.from)) v.heads.push_back(head);
    }
    for (size_t i = 0; i < padAt.size(); i++) v.glow[i] = std::clamp(1 - (drawn - padAt[i]) / AFTERGLOW, 0.0, 1.0);
    return v;
}

// A list to flick through, with the one in use in the middle.
inline std::vector<App::Item> App::items(int list) const {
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

// How loud a sample is from its start to its end, or nothing yet.
inline const App::Outline* App::outline(const string& name, int n) {
    if (outlining.valid() && outlining.wait_for(std::chrono::seconds(0)) == std::future_status::ready) outlines[outlined] = outlining.get();
    const auto& files = sampleFiles(name);
    if (files.empty()) return nullptr;
    const string path = sampleFolder() + name + "/" + files[size_t(n) % files.size()];
    auto it = outlines.find(path);
    if (it != outlines.end()) return &it->second;
    if (outlining.valid()) return nullptr;
    outlined = path;
    outlining = std::async(std::launch::async, [path] {
        const std::vector<float> signal = readWave(path, true).signal;
        Outline peaks(120);
        float most = 1e-6f;
        for (size_t i = 0; i < signal.size(); i++) {
            float& p = peaks[i * peaks.size() / signal.size()];
            p = std::max(p, std::fabs(signal[i]));
            most = std::max(most, p);
        }
        for (float& p : peaks) p /= most;
        return peaks;
    });
    return nullptr;
}

inline void App::drawScan() {
    auto write = [this](Canvas& c, int x, int y, const string& s, Colour colour, bool bold) { screen.text(c, x, y, decode(s), colour, bold); };
    auto small = [this](Canvas& c, int x, int y, const string& s, uint32_t colour, bool bold) { screen.small(c, x, y, s, colour, bold); };
    Scanner::draw(board, landscape(), scanView(), write, small);
    screen.cover(board, BOARD);
    screen.uncover(1);
    drawKinds();
    drawNames();
    const int top = knobTop();
    const Text place = decode(std::to_string(indexOf(0) + 1) + "/" + std::to_string(sampleNames().size()));
    screen.text(LEFT, top, U"samples", BRIGHT, true);
    drawSoundLine(LEFT + 8, screen.cols - LEFT - int(place.size()) - 1);
    screen.text(screen.cols - LEFT - int(place.size()), top, place, DIM);
    for (int list = 0; list < 2; list++) {
        const int row = top + (list ? 6 : 3), here = indexOf(list);
        for (const Item& i : items(list)) {
            screen.text(i.from, row, i.text, i.index == here ? BRIGHT : DIM, i.index == here);
            const Outline* o = outline(list ? look.name : sampleNames()[size_t(i.index)], list || i.index == here ? (list ? i.index : look.n) : 0);
            const int bars = int(i.text.size()) * screen.cw / 4, x = screen.ox + i.from * screen.cw, middle = screen.oy + row * screen.ch + 43;
            for (int k = 0; o && k < bars; k++) {
                float most = 0;
                for (size_t p = o->size() * size_t(k) / size_t(bars); p < o->size() * size_t(k + 1) / size_t(bars); p++) most = std::max(most, (*o)[p]);
                const int high = 1 + int(std::lround(most * 11));
                screen.box(x + 4 * k, middle - high, 2, 2 * high, PALETTE[i.index == here ? BRIGHT : DIM]);
            }
        }
    }
}
