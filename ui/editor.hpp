// The text being edited: cursor, selection, brackets in pairs, undo and redo.

#pragma once

#include "language.hpp"
#include "text.hpp"

#include <algorithm>
#include <sstream>

class Editor {
public:
    std::vector<Text> lines{U""};
    int line = 0, col = 0;
    bool follow = true;                       // keep the cursor in view
    double changed = 0;                       // time of the last unsaved edit

    // The other end of the selection, when there is one.
    struct Spot { int line = -1, col = 0; } anchor;
    Text clipboard;

    // Call before a change. Changes of one kind in a row are undone together.
    void remember(char kind) {
        if (kind != lastEdit || kind == 'x' || now() - lastEditTime > 1.5) {
            history.push_back({lines, line, col});
            if (history.size() > 200) history.erase(history.begin());
        }
        future.clear();
        lastEdit = kind;
        lastEditTime = now();
        changed = now();
        if (kind != 'k' && kind != 'm') follow = true;       // turning a knob or muting leaves the view alone
    }

    void forget() { history.pop_back(); }     // the change did not happen after all
    void forgetAll() { history.clear(); future.clear(); lastEdit = 0; }      // it is another text now
    bool undo() { return step(history, future); }
    bool redo() { return step(future, history); }

    // ---- selection

    bool selected() const { return anchor.line >= 0 && anchor.line < int(lines.size()) && (anchor.line != line || anchor.col != col); }

    // Its two ends in order.
    std::pair<Spot, Spot> selection() const {
        Spot a = anchor, b{line, col};
        a.col = std::clamp(a.col, 0, int(lines[size_t(a.line)].size()));
        if (b.line < a.line || (b.line == a.line && b.col < a.col)) std::swap(a, b);
        return {a, b};
    }

    bool inSelection(int l, int c) const {
        if (!selected()) return false;
        auto [a, b] = selection();
        return (l > a.line || (l == a.line && c >= a.col)) && (l < b.line || (l == b.line && c < b.col));
    }

    void selectAll() {
        anchor = {0, 0};
        line = int(lines.size()) - 1;
        col = int(lines.back().size());
        follow = true;
    }

    Text selectedText() const {
        if (!selected()) return {};
        auto [a, b] = selection();
        if (a.line == b.line) return lines[size_t(a.line)].substr(size_t(a.col), size_t(b.col - a.col));
        Text t = lines[size_t(a.line)].substr(size_t(a.col)) + U"\n";
        for (int i = a.line + 1; i < b.line; i++) t += lines[size_t(i)] + U"\n";
        return t + lines[size_t(b.line)].substr(0, size_t(b.col));
    }

    // Without a selection, the whole line.
    void copy() {
        wholeLine = !selected();
        clipboard = wholeLine ? lines[size_t(line)] : selectedText();
    }

    void cut() {
        copy();
        remember('x');
        if (selected()) { erase(); return; }
        lines.erase(lines.begin() + line);
        if (lines.empty()) lines.push_back(U"");
        line = std::min(line, int(lines.size()) - 1);
        col = std::min(col, int(lines[size_t(line)].size()));
    }

    void paste() {
        if (clipboard.empty() && !wholeLine) return;
        remember('x');
        erase();
        if (wholeLine) lines.insert(lines.begin() + line++, clipboard);
        else put(clipboard);
    }
    void type(const Text& t) { remember('x'); erase(); put(t); }

    // ---- typing

    void insert(char32_t c) {
        static const Text OPEN = U"([{<", CLOSE = U")]}>";
        const size_t open = OPEN.find(c), close = CLOSE.find(c);
        if (selected() && open != Text::npos) {                         // brackets go around it
            remember('x');
            auto [a, b] = selection();
            lines[size_t(b.line)].insert(size_t(b.col), 1, CLOSE[open]);
            lines[size_t(a.line)].insert(size_t(a.col), 1, c);
            anchor = {a.line, a.col + 1};
            line = b.line;
            col = b.col + (a.line == b.line);
            return;
        }
        remember(selected() ? 'x' : 'i');
        erase();
        Text& l = lines[size_t(line)];
        const char32_t next = col < int(l.size()) ? l[size_t(col)] : U' ';
        const string before = plain(l.substr(0, size_t(col)));
        const bool comment = Compiler::comment(before) < before.size();
        if (!comment && close != Text::npos && next == c && std::count(l.begin(), l.end(), OPEN[close]) <= std::count(l.begin(), l.end(), c)) {
            col++;                                                      // it came along with its opening one
            return;
        }
        l.insert(size_t(col), 1, c);
        if (!comment && open != Text::npos && (next == U' ' || CLOSE.find(next) != Text::npos)) l.insert(size_t(col) + 1, 1, CLOSE[open]);
        col++;
    }

    void newline() {
        remember('x');
        erase();
        Text rest = lines[size_t(line)].substr(size_t(col));
        size_t indent = std::min(lines[size_t(line)].find_first_not_of(U' '), lines[size_t(line)].size());
        if (blank(lines[size_t(line)])) {                               // a second Enter leaves the part
            lines[size_t(line)].clear();
            indent = 0;
            col = 0;
        }
        indent = std::min(indent, size_t(col));
        lines[size_t(line)].resize(size_t(col));
        string before = plain(lines[size_t(line)]);
        if (blank(rest) && (!Compiler::partName(before).empty() || opens(before))) indent += 2;
        lines.insert(lines.begin() + line + 1, Text(indent, U' ') + rest);
        line++;
        col = int(indent);
    }

    void backspace() {
        if (selected()) { remember('x'); erase(); return; }
        Text& l = lines[size_t(line)];
        if (col > 1 && col % 2 == 0 && blank(l.substr(0, size_t(col)))) {      // one step of indentation
            remember('b');
            l.erase(size_t(col -= 2), 2);
        } else if (col > 0) {
            remember('b');
            const bool pair = col < int(l.size()) && (l.compare(size_t(col) - 1, 2, U"()") == 0 || l.compare(size_t(col) - 1, 2, U"[]") == 0 ||
                                                      l.compare(size_t(col) - 1, 2, U"{}") == 0 || l.compare(size_t(col) - 1, 2, U"<>") == 0);
            l.erase(size_t(--col), pair ? 2 : 1);
        } else if (line > 0) {
            remember('x');
            col = int(lines[size_t(line) - 1].size());
            lines[size_t(line) - 1] += lines[size_t(line)];
            lines.erase(lines.begin() + line--);
        }
        anchor.line = -1;
    }

    void forwardDelete() {
        if (selected()) { backspace(); return; }
        const int l = line, c = col;
        move(0, 1);
        if (l == line && c == col) return;
        remember('b');
        if (l != line) {
            lines[size_t(l)] += lines[size_t(line)];
            lines.erase(lines.begin() + line);
        } else lines[size_t(l)].erase(size_t(c), 1);
        line = l;
        col = c;
    }

    void move(int dl, int dc, bool extend = false) {
        lastEdit = 0;
        follow = true;
        const bool had = selected();
        if (!extend && had && dc) {                                     // to the end of the selection
            auto [a, b] = selection();
            line = dc < 0 ? a.line : b.line;
            col = dc < 0 ? a.col : b.col;
            anchor.line = -1;
            return;
        }
        if (!extend) anchor.line = -1;
        else if (!had) anchor = {line, col};
        if (dc) {
            col += dc;
            if (col < 0 && line > 0) col = int(lines[size_t(--line)].size());
            else if (col > int(lines[size_t(line)].size()) && line + 1 < int(lines.size())) { line++; col = 0; }
        }
        line = std::clamp(line + dl, 0, int(lines.size()) - 1);
        col = std::clamp(col, 0, int(lines[size_t(line)].size()));
    }
    void home(bool extend = false) { move(0, 0, extend); col = 0; }
    void end(bool extend = false) { move(0, 0, extend); col = int(lines[size_t(line)].size()); }

protected:
    char lastEdit = 0;

private:
    struct Snapshot { std::vector<Text> lines; int line, col; };
    std::vector<Snapshot> history, future;
    double lastEditTime = 0;
    bool wholeLine = false;                   // the clipboard is a line, not a piece of one

    bool step(std::vector<Snapshot>& from, std::vector<Snapshot>& to) {
        if (from.empty()) return false;
        to.push_back({lines, line, col});
        lines = from.back().lines;
        line = from.back().line;
        col = from.back().col;
        from.pop_back();
        lastEdit = 0;
        anchor.line = -1;
        changed = now();
        follow = true;
        return true;
    }

    // Takes the selection away, if there is one.
    void erase() {
        if (selected()) {
            auto [a, b] = selection();
            lines[size_t(a.line)] = lines[size_t(a.line)].substr(0, size_t(a.col)) + lines[size_t(b.line)].substr(size_t(b.col));
            lines.erase(lines.begin() + a.line + 1, lines.begin() + b.line + 1);
            line = a.line;
            col = a.col;
        }
        anchor.line = -1;
    }

    void put(const Text& t) {
        for (char32_t c : t) {
            Text& l = lines[size_t(line)];
            if (c == U'\n') {
                Text rest = l.substr(size_t(col));
                l.resize(size_t(col));
                lines.insert(lines.begin() + ++line, rest);
                col = 0;
            } else l.insert(size_t(col++), 1, c);
        }
    }

    // A line such as "every 4", which needs lines under it.
    static bool opens(const string& s) {
        std::istringstream in(s);
        string word, second, third;
        in >> word >> second >> third;
        if (s.compare(0, 6, "synth ") == 0 && !second.empty() && second[0] != '#') return true;
        if (s.compare(0, 6, "scene ") == 0 && !second.empty() && second[0] != '#' && third.empty()) return true;
        if (s.compare(0, 4, "key ") == 0 && third == "hold") return true;
        if (word == "global" && s[0] != ' ' && (second.empty() || second[0] == '#')) return true;
        size_t from = s.find_first_not_of(' ');
        return from != string::npos && BLOCKS.count(s.substr(from, s.find_first_of(" :", from) - from)) && s.find(": ") == string::npos;
    }
};
