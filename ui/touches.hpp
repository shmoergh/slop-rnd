// What a finger can do on every page. Shown in "help" under the code, and as a
// page of its own with F1 on the other pages.

#pragma once

#include "app.hpp"

struct Touch { const char *what, *does; };

// In the order of the pages: the code, the library, the pieces, the sound, the samples.
static const char* const TOUCH_PAGES[] = {"CODE", "LIBRARY", "PIECES", "SOUND", "SAMPLES"};

inline const std::vector<Touch>& touchesOf(int page) {
    static const std::vector<Touch> ALL[] = {
        {{"hold a scene", "copy, edit or remove it"},
         {"hold the name of a part", "copy it, open its sound, keep it, remove it"},
         {"hold sound of ...", "open, copy or keep that sound"},
         {"pull a name onto a scene", "the part plays there too"},
         {"pull from a square 1 to 8", "to a word: that knob turns it from now on"},
         {"tap a lit square twice", "its knob lets go"},
         {"tap left of a part", "run it, then mute and unmute it"},
         {"tap a mark behind a part", "it goes into that scene, or out of it"},
         {"tap a scene, or +", "it starts at the next bar, or a new one is made"},
         {"tap sound of ...", "open that sound"},
         {"drag the code", "scroll"},
         {"slide a knob or a fader", "it changes the value in the code"},
         {"tap a mistake", "take the message away"},
         {"tap a part under global", "the others dip when it plays"},
         {"tap TOO LOUD", "put it out"},
         {"tap the arrow by the views", "hide what is under the code"}},
        {{"tap a beat or a sound", "hear it in the piece"},
         {"tap a part", "the one it is for"},
         {"tap a step", "a hit more or less"},
         {"tap a square by a line", "switch that line off, or on"},
         {"fuller, thinner ...", "rewrite the pattern"},
         {"edit, under sounds", "open the sound with its modules"},
         {"take", "it stays in the piece"},
         {"back", "as it was before"},
         {"keep", "put it under yours"},
         {"tap one of yours again", "give it another name"}},
        {{"tap a piece or a take", "choose it"},
         {"load", "it comes in at the next bar"},
         {"keep", "keep the open piece as a new take"},
         {"tap the chosen name", "type another name"},
         {"+ new", "a new piece with a kick"},
         {"remove", "undo brings the last one back"},
         {"copy to the stick", "everything, onto a USB stick"},
         {"bring back", "what is on the stick and not here"},
         {"keyboard", "the layout of its keys"}},
        {{"tap a module", "show its knobs"},
         {"slide a knob", "turn it"},
         {"drag orange onto a module", "it moves that one; again to cut the wire"},
         {"drag orange onto a knob", "it moves that knob"},
         {"drag a source", "onto an effect or out, to send it there"},
         {"drag an effect", "onto another one, to take its place"},
         {"+ module", "add one"},
         {"tap 1/2 above the knobs", "the next knobs"},
         {"slide along the keys", "hear those notes"},
         {"tap keys", "put them away, or back"},
         {"tap a name, or + new", "another sound, or a new one"},
         {"tap the name at the top", "back to the code"}},
        {{"drag the rows sideways", "go through the folders and samples"},
         {"use it, add it", "put the sample into the sound"},
         {"tap a slice", "hear it, and pick it for the steps"},
         {"tap one of the 16 steps", "play the picked slice there, or nothing"},
         {"drag the orange ends", "use only that piece of the sample"},
         {"cut into", "how many slices"},
         {"+ new", "add a part that plays this sample"}}};
    return ALL[page];
}

inline int App::touchPage() const { return page == LIBRARY_PAGE ? 1 : page == FILES_PAGE ? 2 : page == SOUND_PAGE ? 3 + scanning : 0; }

// ---- under the code

static constexpr int TOUCH_ROWS = 6;

inline void App::drawTouches(int left, int top, int wide) {
    int x = left;
    for (int p = 0; p < 5; p++) {
        const string name = TOUCH_PAGES[p];
        const int w = int(name.size()) * 8;
        screen.small(x, top + 34, name, PALETTE[p == touchesFor ? BRIGHT : DIM], p == touchesFor);
        if (p == touchesFor) screen.box(x, top + 52, w, 2, PALETTE[BRIGHT]);
        helpSpots.push_back({HelpSpot::TOUCHES, x - 12, top + 32, w + 24, 34, p, ""});
        x += w + 24;
    }
    const std::vector<Touch>& all = touchesOf(touchesFor);
    const int n = int(all.size()), pages = (n + TOUCH_ROWS - 1) / TOUCH_ROWS, here = wordPage % pages;
    if (pages > 1) {
        const string more = "MORE " + std::to_string(here + 1) + "/" + std::to_string(pages);
        const int w = int(more.size()) * 8 + 20, at = left + wide - w;
        screen.box(at, top + 30, w, 26, PALETTE[AMBER]);
        screen.small(at + 10, top + 35, more, BACK, true);
        helpSpots.push_back({HelpSpot::MORE, at - 12, top + 30, w + 24, 36, 0, ""});
    }
    for (int k = 0; k < TOUCH_ROWS && here * TOUCH_ROWS + k < n; k++) {
        const Touch& t = all[size_t(here * TOUCH_ROWS + k)];
        const int y = top + 66 + k * 19;
        screen.small(left, y, t.what, PALETTE[BRIGHT], true);
        screen.small(left + 30 * 8, y, t.does, PALETTE[AMBER], false);
    }
}

// ---- a page of its own

inline void App::showSheet(bool on) {
    if (sheet == on) return;
    skipAnimation();
    sheet = on;
    grip = {};
    screen.uncover();
    follow = true;
}

inline void App::drawSheet() {
    screen.clear();
    drawHeader();
    drawButtons("");
    const int left = screen.ox + LEFT * screen.cw;
    auto letters = [this](int x, int y, const string& s, uint32_t c, bool bold) { for (char k : s) { screen.letter(x, y, char32_t(static_cast<unsigned char>(k)), c, bold); x += screen.cw; } };
    letters(left, 84, "what you can touch here", PALETTE[BRIGHT], true);
    int y = 142;
    for (const Touch& t : touchesOf(touchPage())) {
        letters(left, y, t.what, PALETTE[BRIGHT], false);
        screen.small(left, y + 30, t.does, PALETTE[AMBER], false);
        screen.box(left, y + 58, screen.wide() - 2 * left, 1, FAINT);
        y += 72;
    }
    screen.small(left, y + 8, "TAP ANYWHERE TO GO BACK", PALETTE[DIM], true);
}

// ---- a word about holding, until it has been done once

inline void App::tellHold(const Text& t) {
    int& told = holdsTold;
    if (told < 0) { auto it = settings.find("hold"); told = it == settings.end() ? 0 : atoi(it->second.c_str()); }
    if (told >= 3 || now() < hintUntil) return;
    settings["hold"] = std::to_string(++told);
    saveSettings();
    say(t);
}

inline void App::knowsHold() {
    if (holdsTold >= 3 || (settings.count("hold") && atoi(settings["hold"].c_str()) >= 3)) return;
    settings["hold"] = std::to_string(holdsTold = 3);
    saveSettings();
}
