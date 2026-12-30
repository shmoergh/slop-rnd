// Help with writing: the list of words that fit while you type, and the view
// under the code that explains the word at the cursor. Both are made of words.hpp.

#pragma once

#include "app.hpp"

// ---- the list

inline void App::offer() {
    std::vector<string> code;
    for (const Text& l : lines) code.push_back(plain(l));
    Names there;
    there.samples = sampleNames();
    there.synths = synthNames();
    for (const Shape::Unit* u : shape().all(Shape::PART)) there.parts.push_back(u->name);
    for (const Shape::Unit* u : shape().all(Shape::SCENE)) there.scenes.push_back(u->name);
    offered.all = Editor::selected() ? std::vector<Offer>{} : offersAt(code, line, col, there);
    offered.pick = offered.from = 0;
    offered.chosen = false;
    offered.line = line;
    offered.col = col;
    offered.was = lines[size_t(line)];
}

inline void App::takeOffer(int i) {
    const Offer o = offered.all[size_t(i)];
    offered.all.clear();
    remember('x');
    Text& l = lines[size_t(line)];
    const bool space = o.goesOn && (col >= int(l.size()) || l[size_t(col)] != U' ');
    const Text put = decode(o.put) + (space ? U" " : U"");
    l.replace(o.from, size_t(col) - o.from, put);
    col = int(o.from + put.size());
    if (o.goesOn) offer();                     // and what can come after it
}

// Tab takes the first one, or the one chosen with the arrows. Enter takes only one that was chosen.
inline bool App::offerKey(int code) {
    if (!offering()) return false;
    const int n = int(offered.all.size());
    if (code == KeyPress::TAB || (code == KeyPress::ENTER && offered.chosen)) takeOffer(offered.pick);
    else if (code == KeyPress::ESCAPE) offered.all.clear();
    else if (code == KeyPress::DOWN) { if (offered.chosen || n == 1) offered.pick = (offered.pick + 1) % n; else if (n > 1) offered.pick = 1; offered.chosen = true; }
    else if (code == KeyPress::UP && offered.chosen) offered.pick = (offered.pick + n - 1) % n;
    else return false;
    return true;
}

inline bool App::offerTap(int x, int y) {
    if (!offering() || !offered.rows || x < offered.x || x >= offered.x + offered.w || y < offered.y || y >= offered.y + offered.rows * screen.ch) return false;
    takeOffer(offered.from + (y - offered.y) / screen.ch);
    return true;
}

// It stands under the cursor, or over it when there is no room.
inline void App::drawOffers(int cursorRow) {
    offered.rows = 0;
    if (!offering()) return;
    const int n = int(offered.all.size()), rows = std::min(n, OFFERS), at = TOP + cursorRow - scroll;
    if (offered.pick < offered.from) offered.from = offered.pick;
    if (offered.pick >= offered.from + rows) offered.from = offered.pick - rows + 1;
    int row, left;
    if (!offered.all[0].put.empty() && int(offered.all[0].from) < col ? !rowOf(line, offered.all[0].from, row, left) : true) left = CODE + layout[size_t(cursorRow)].left + col - layout[size_t(cursorRow)].from;
    row = at + 1 + rows <= codeBottom() ? at + 1 : at - rows;
    if (row < TOP) return;

    size_t word = 0, says = 0;
    for (int i = 0; i < rows; i++) {
        const Offer& o = offered.all[size_t(offered.from + i)];
        word = std::max(word, o.name.size());
        says = std::max(says, o.says.size());
    }
    const int END = 52, cw = screen.cw, ch = screen.ch;            // left of the squares
    word = std::min(word, size_t(END - LEFT - 6));
    const int wide = std::min(int(word) + 2 + (says ? (int(says) * 8 + 8) / cw + 1 : 0) + 4, END - LEFT);
    left = std::clamp(left - 1, LEFT, END - wide);
    offered.x = screen.ox + left * cw;
    offered.y = screen.oy + row * ch;
    offered.w = wide * cw;
    offered.rows = rows;

    screen.wipe(left, row, wide, rows);
    for (int i = 0; i < rows; i++) {
        const Offer& o = offered.all[size_t(offered.from + i)];
        const bool here = offered.from + i == offered.pick;
        const int y = offered.y + i * ch, x = offered.x + (int(word) + 2) * cw;
        if (here) for (int c = 0; c < wide; c++) screen.put(left + c, row + i, U' ', AMBER, false, true);
        const Text name = decode(o.name.substr(0, word));
        for (size_t c = 0; c < name.size(); c++) screen.put(left + 1 + int(c), row + i, name[c], here ? AMBER : BRIGHT, here, here);
        const int room = (offered.x + offered.w - x - (here ? 42 : 8)) / 8;
        string text = o.says;
        if (int(text.size()) > room) text = room > 3 ? text.substr(0, size_t(room - 2)) + ".." : "";
        screen.small(x, y + 7, text, here ? BACK : PALETTE[AMBER], false);
        if (here) {                            // the key that takes it
            screen.box(offered.x + offered.w - 38, y + 4, 32, 20, BACK);
            screen.small(offered.x + offered.w - 34, y + 6, "TAB", PALETTE[BRIGHT], true);
        }
    }
    const uint32_t edge = PALETTE[DIM];
    const int h = rows * ch;
    screen.box(offered.x, offered.y, offered.w, 1, edge);
    screen.box(offered.x, offered.y + h - 1, offered.w, 1, edge);
    screen.box(offered.x, offered.y, 1, h, edge);
    screen.box(offered.x + offered.w - 1, offered.y, 1, h, edge);
    if (n > rows) screen.box(offered.x + offered.w - 4, offered.y + h * offered.from / n, 3, h * rows / n, PALETTE[BRIGHT]);      // there are more
}

// ---- the view under the code

static constexpr int TOUCH = Help::SYNTH + 1;       // after the groups of words

inline void App::toggleHelp() {
    if (leaving) return;
    if (page != CODE_PAGE) { showSheet(!sheet); return; }
    if (view == HELP_VIEW && panelOn()) { view = viewBefore; return; }
    if (view != HELP_VIEW) viewBefore = view;
    view = HELP_VIEW;
    showPanel(true);
}

// What to explain: the choice in the list, a word that was tapped, or what is at the cursor.
inline App::Topic App::topic() const {
    auto from = [](const Help* h) { return h ? Topic{h->word, h->also, h->says, h->examples, h->group} : Topic{}; };
    const Shape::Unit* u = unitAt(line);
    const bool synth = u && u->kind == Shape::SOUND && line > u->first;
    if (!asked.empty() && askedLine == line && askedCol == col) {
        for (const Help& h : helps()) if (h.word == asked && h.group == askedGroup) return from(&h);
    }
    const string l = plain(lines[size_t(line)]);
    const size_t start = l.find_first_not_of(' ');
    if (offering()) {
        const Offer& o = offered.all[size_t(offered.pick)];
        const bool value = start != string::npos && o.from > start;
        const Help* h = value ? helpFor(o.put, false, true) : line && start ? helpFor(o.put, synth) : nullptr;
        if (!value && !start) for (const Help& p : helps()) if (p.group == Help::PIECE && p.word == o.put) h = &p;
        if (h) return from(h);
    }
    if (start == string::npos) return {};

    auto letter = [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '#'; };
    size_t at = std::min(size_t(col), l.size());
    if (at > 0 && (at == l.size() || !letter(l[at])) && letter(l[at - 1])) at--;
    if (at < l.size() && letter(l[at])) {
        size_t a = at, b = at;
        while (a > 0 && letter(l[a - 1])) a--;
        while (b < l.size() && letter(l[b])) b++;
        const string w = l.substr(a, b - a);
        if (!start && a == 0) {
            for (const Help& h : helps()) if (h.group == Help::PIECE && h.word == (Compiler::partName(l).empty() ? w : "part")) return from(&h);
        } else if (a == start) { if (const Help* h = helpFor(w, synth)) return from(h); }
        else if (const Help* h = helpFor(w, false, true); h && (MOVEMENTS.count(w) || h->word == "over" || h->word == "to" || h->word == "at" || h->word == "control" || h->word == "follow")) return from(h);
        if (std::binary_search(sampleNames().begin(), sampleNames().end(), w)) {
            const int n = countOf(w);
            return {w, "", "A folder with " + std::to_string(n) + (n == 1 ? " sample." : " samples. A number after it picks one, counted from 0."), {"sound " + w + "*4", "sound " + w + (n > 1 ? ":1" : "")}, Help::NOTES};
        }
        if (SYNTHS.count(w)) return {w, "", "A synth. It plays the notes of the part. To look inside, press edit under sounds in the library.", {"sound " + w}, Help::NOTES};
    } else {                                   // a sign of the rhythm
        for (size_t p : {at, at ? at - 1 : 0}) if (p < l.size() && l[p] != ' ' && !letter(l[p]))
            for (const Help& h : helps()) if (h.group == Help::STEPS && (h.word.find(l[p]) != string::npos || (strchr(",|", l[p]) && h.word == "[ ]") || (l[p] == '-' && h.word == "~")) && l[p] != '.' ) return from(&h);
    }
    const string w = l.substr(start, l.find_first_of(" :", start) - start);
    if (!start) { for (const Help& h : helps()) if (h.group == Help::PIECE && h.word == (Compiler::partName(l).empty() ? w : "part")) return from(&h); return {}; }
    return from(helpFor(w, synth));
}

inline void App::touchHelp() {
    finger.ours = false;
    for (const HelpSpot& s : std::vector<HelpSpot>(helpSpots)) {
        if (finger.x < s.x || finger.x >= s.x + s.w || finger.y < s.y || finger.y >= s.y + s.h) continue;
        if (s.kind == HelpSpot::ALL) {
            if (asked.empty() || askedLine != line || askedCol != col) askedGroup = -1;      // else the group of that word
            allWords = !allWords;
            asked.clear();
            wordPage = 0;
        }
        else if (s.kind == HelpSpot::GROUP) { allWords = true; askedGroup = s.index; wordPage = 0; }
        else if (s.kind == HelpSpot::MORE) wordPage++;
        else if (s.kind == HelpSpot::TOUCHES) { touchesFor = s.index; wordPage = 0; allWords = true; askedGroup = TOUCH; }
        else if (s.kind == HelpSpot::WORD) { allWords = false; asked = s.text; askedGroup = s.index; askedLine = line; askedCol = col; }
        else useExample(s.text, s.index);
        return;
    }
}

// Puts an example into the code, where it belongs, and plays it if the part plays.
inline void App::useExample(const string& example, int group) {
    std::vector<Text> fresh;
    { std::istringstream in(example); for (string l; std::getline(in, l);) fresh.push_back(decode(l)); }
    auto wrong = [](const Text& t) { try { Compiler::compile(plainLines(t)); } catch (const Mistake& m) { return m.text; } catch (const TooMuch& m) { return string(m.what()); } return string(); };
    offered.all.clear();
    if (group == Help::STEPS) {                // goes in where the cursor is
        Block b;
        if (!blockAt(line, b)) { say(U"put the cursor behind sound or notes first"); return; }
        const bool gap = col > 0 && lines[size_t(line)][size_t(col) - 1] != U' ' && !strchr("[<{(", int(std::min<char32_t>(lines[size_t(line)][size_t(col) - 1], 127)));
        type((gap ? U" " : U"") + fresh[0]);
        return;
    }
    if (group == Help::PIECE || example.compare(0, 6, "global") == 0) {
        const string word = example.substr(0, example.find_first_of(" \n:"));
        for (size_t i = 0; i < lines.size(); i++)
            if ((word == "tempo" || word == "scale" || word == "global") && (lines[i] == decode(word) || lines[i].compare(0, word.size() + 1, decode(word) + U" ") == 0)) {
                line = int(i);
                col = int(word.size());
                follow = true;
                say(U"it is here already");
                return;
            }
        remember('x');
        const Shape::Unit* u = unitAt(line);
        int at = u ? u->last + 1 : int(lines.size());
        if (u) { fresh.insert(fresh.begin(), U""); if (at < int(lines.size()) && !blank(lines[size_t(at)])) fresh.push_back(U""); }
        lines.insert(lines.begin() + at, fresh.begin(), fresh.end());
        line = at + (u ? 1 : 0);
        col = int(lines[size_t(line)].size());
        anchor.line = -1;
        return;
    }

    Block b;
    const Shape::Unit* u = unitAt(line);
    const bool synth = u && u->kind == Shape::SOUND, needsSynth = group == Help::SYNTH;
    if (!u || !blockAt(line, b) || (needsSynth ? !synth : u->kind != Shape::PART && !synth)) {
        say(needsSynth ? U"put the cursor in a sound of your own first" : U"put the cursor in a part first");
        return;
    }
    const Text before = blockText(b);
    const string word = example.substr(0, example.find_first_of(" :"));
    const size_t indent = indentOf(b);
    auto is = [&](int i, size_t in) { const string l = plain(lines[size_t(i)]); return l.size() > in && l.find_first_not_of(' ') == in && l.compare(in, word.size(), word) == 0 && (l.size() == in + word.size() || strchr(" :", l[in + word.size()])); };
    // The line at the cursor if it has the same word, or the one the part has already
    int at = -1;
    size_t in = indent;
    if (line > b.first) { const size_t own = std::min(lines[size_t(line)].find_first_not_of(U' '), lines[size_t(line)].size()); if (is(line, own)) { at = line; in = own; } }
    const bool factor = example.find(" * ") != string::npos, once = group == Help::NOTES || group == Help::EFFECTS || group == Help::DETAIL || needsSynth;
    if (at < 0 && once && !factor && !needsSynth) for (int i = b.first + 1; i <= b.last; i++) if (is(i, indent)) at = i;
    if (at < 0 && word == "sound" && lines[size_t(b.first)].find(U": ") != Text::npos) { say(U"this part has its sound in its first line"); return; }

    lastEdit = 0;
    const std::vector<Text> was = lines;
    std::vector<Text> next = lines;
    const Text code = Text(in, U' ') + fresh[0];
    if (at >= 0) next[size_t(at)] = code;
    else {
        at = b.last + 1;
        if (synth) for (int i = b.first + 1; i <= b.last; i++) { const string l = plain(lines[size_t(i)]); if (l.compare(0, indent + 3, string(indent, ' ') + "out") == 0) at = i; }
        next.insert(next.begin() + at, code);
    }
    lines = next;
    Block now;
    blockAt(b.first, now);
    const string mistake = wrong(blockText(now));
    lines = was;
    if (!mistake.empty() && wrong(before).empty()) { say(decode(mistake)); return; }
    remember('x');
    lines = next;
    line = at;
    col = int(code.size());
    anchor.line = -1;
    asked.clear();
    if (known.count(nameOf(before)) && known[nameOf(before)] == before) follows(before, blockText(now));
}

inline void App::drawHelp() {
    helpSpots.clear();
    const int top = fadersTop(), left = screen.ox + LEFT * screen.cw, wide = (screen.cols - 2 * LEFT) * screen.cw;
    auto letters = [this](int x, int y, const Text& s, uint32_t c, bool bold) { for (char32_t k : s) { screen.letter(x, y, k, c, bold); x += screen.cw; } };
    auto chip = [&](int x, int y, int w, int h, uint32_t c) {
        screen.box(x, y, w, 1, c);
        screen.box(x, y + h - 1, w, 1, c);
        screen.box(x, y, 1, h, c);
        screen.box(x + w - 1, y, 1, h, c);
    };
    const Topic t = topic();
    const bool all = allWords || t.word.empty();

    if (!all) {
        letters(left, top - 2, decode(t.word), PALETTE[BRIGHT], true);
        const string more = "ALL WORDS";
        const int bw = int(more.size()) * 8 + 20, bx = left + wide - bw;
        chip(bx, top - 2, bw, 30, PALETTE[DIM]);
        screen.small(bx + 10, top + 5, more, PALETTE[AMBER], true);
        helpSpots.push_back({HelpSpot::ALL, bx - 12, top - 12, bw + 24, 46, 0, ""});
        // What it does, in two lines of small letters
        string says = t.says;
        int y = top + 32;
        for (int k = 0; k < 2 && !says.empty(); k++, y += 19) {
            size_t size = std::min<size_t>(says.size(), size_t(wide / 8));
            if (size < says.size()) size = std::min(says.rfind(' ', size), size);
            screen.small(left, y, says.substr(0, size), PALETTE[AMBER], false);
            says.erase(0, std::min(size + 1, says.size()));
        }
        // Examples to tap
        y = top + 76;
        for (size_t k = 0; k < std::min<size_t>(t.examples.size(), 3); k++, y += 35) {
            const string& e = t.examples[k];
            string shown = e;
            for (size_t n; (n = shown.find('\n')) != string::npos;) shown.replace(n, 1, " /");
            if (int(shown.size()) > screen.cols - 2 * LEFT - 6) shown = shown.substr(0, size_t(screen.cols - 2 * LEFT - 8)) + "..";
            chip(left, y, wide, 32, FAINT);
            letters(left + 12, y + 2, decode(shown), PALETTE[BRIGHT], false);
            sign([this](int x, int j, int w, int h, uint32_t c) { screen.box(x, j, w, h, c); }, KEEP, left + wide - 28, y + 10, PALETTE[AMBER]);
            helpSpots.push_back({HelpSpot::EXAMPLE, left, y - 1, wide, 35, t.group, e});
        }
        return;
    }

    // All words, in groups. Without a choice, those that fit where the cursor is.
    static constexpr const char* GROUPS[] = {"steps", "notes", "effects", "changes", "chance", "piece", "synth", "touch"};
    const Shape::Unit* u = unitAt(line);
    const bool inside = u && line <= u->last + 1 && !(blank(lines[size_t(line)]) && lines[size_t(line)].empty());
    const int group = askedGroup >= 0 && askedGroup <= TOUCH ? askedGroup : inside && u->kind == Shape::SOUND ? int(Help::SYNTH) : inside && u->kind == Shape::PART ? int(Help::EFFECTS) : TOUCH;
    int x = left, letterCount = 0;
    for (const char* g : GROUPS) letterCount += int(strlen(g));
    const int gap = (wide - letterCount * screen.cw) / 7;
    for (int k = 0; k < 8; k++) {
        const int g = k ? k - 1 : TOUCH;       // it stands first
        const Text name = decode(GROUPS[g]);
        const int w = int(name.size()) * screen.cw;
        letters(x, top - 4, name, PALETTE[g == group ? BRIGHT : DIM], g == group);
        if (g == group) screen.box(x, top + 24, w, 2, PALETTE[BRIGHT]);
        helpSpots.push_back({HelpSpot::GROUP, x - gap / 2, top - 14, w + gap, 46, g, ""});
        x += w + gap;
    }
    if (group == TOUCH) { drawTouches(left, top, wide); return; }
    std::vector<const Help*> words;
    for (const Help& h : helps()) if (h.group == group) words.push_back(&h);
    constexpr int ACROSS = 5, DOWN = 4, HIGH = 36;
    const int per = ACROSS * DOWN, n = int(words.size()), pages = n <= per ? 1 : (n + per - 2) / (per - 1), here = wordPage % pages, step = wide / ACROSS;
    const int from = here * (pages > 1 ? per - 1 : per), shown = std::min(n - from, pages > 1 ? per - 1 : per);
    for (int k = 0; k < shown + (pages > 1); k++) {
        const int cx = left + k % ACROSS * step, cy = top + 36 + k / ACROSS * HIGH;
        chip(cx, cy, step - 6, HIGH - 5, k < shown ? FAINT : PALETTE[DIM]);
        if (k == shown) {
            screen.small(cx + 10, cy + 8, "MORE " + std::to_string(here + 1) + "/" + std::to_string(pages), PALETTE[AMBER], true);
            helpSpots.push_back({HelpSpot::MORE, cx, cy, step, HIGH, 0, ""});
            continue;
        }
        const string& w = words[size_t(from + k)]->word;
        if (int(w.size()) * screen.cw <= step - 18) letters(cx + 8, cy + 2, decode(w), PALETTE[AMBER], false);
        else screen.small(cx + 8, cy + 8, w, PALETTE[AMBER], true);
        helpSpots.push_back({HelpSpot::WORD, cx, cy, step, HIGH, group, w});
    }
}
