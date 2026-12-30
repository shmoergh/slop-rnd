// The editor: what is on the screen and what it does. The class is here, and
// its functions are in play.hpp, devices.hpp, menus.hpp, meters.hpp, finder.hpp,
// code_page.hpp, strip.hpp, connect.hpp, panel.hpp, sound_page.hpp, scan_page.hpp, files_page.hpp
// and intro.hpp.

#pragma once

#include "editor.hpp"
#include "keyboard.hpp"
#include "midi.hpp"
#include "patterns.hpp"
#include "details.hpp"
#include "screen.hpp"
#include "sockets.hpp"
#include "player.hpp"
#include "scanner.hpp"
#include "words.hpp"
#include "shelf.hpp"
#include "stick.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

// ---------------------------------------------------------------- Knobs

// Where a knob's value sits in the code.
struct Setting {
    bool present = false, number = false;
    int line = 0, from = 0, to = 0;
    double value = 0;
};

// ---------------------------------------------------------------- Editor

// The synths of SuperDirt. Every other sound is a folder of samples.
static const std::set<string> SYNTHS = {
    "super808", "superchip", "superclap", "supercomparator", "superfm", "superfork", "supergong", "supergrind",
    "superhammond", "superhat", "superhex", "superhoover", "superkick", "supermandolin", "supernoise", "superpiano",
    "superprimes", "superpwm", "superreese", "supersaw", "supersiren", "supersnare", "supersquare", "superstatic",
    "supertron", "supervibe", "superwavemechanics", "superzow", "cyclo", "gabor", "imp", "in", "inr", "pmsin", "psin",
    "soshats", "soskick", "sossnare", "sostoms"};

static bool soundExists(string name) {
    static const string folder = string(getenv("HOME")) + "/.local/share/SuperCollider/downloaded-quarks/Dirt-Samples/";
    return SYNTHS.count(name) || !exists(folder.c_str()) || exists((folder + name).c_str());
}

// How long a sample is, or 0.
static double sampleSeconds(const string& name, int n) {
    static std::map<string, double> known;
    const auto& files = sampleFiles(name);
    if (files.empty()) return 0;
    const string path = sampleFolder() + name + "/" + files[size_t(n) % files.size()];
    auto it = known.find(path);
    return it != known.end() ? it->second : known[path] = readWave(path, false).seconds;
}

static std::shared_ptr<const Patch> measured(Patch p) {
    for (const Module& m : p.modules)
        if (m.kind->word == "sample")
            if (double s = sampleSeconds(m.dials[0].choice, int(m.dials[1].value))) p.seconds[m.id] = s;
    return std::make_shared<const Patch>(p);
}

struct Block { int first, last; };   // inclusive line numbers

// What is wrong with a block, or what it waits for. The place is a line of the
// block and a letter in it.
struct Message { Text text; bool error; int line = 0, column = 0; };

static volatile sig_atomic_t quit = 0;

class App : private Editor {
public:
    App(string sessionFile, bool playChime) : file(std::move(sessionFile)), chime(playChime) {
        findPiece();
        load();
        loadSettings();
        openDevices();
        std::ifstream(loadTimesFile()) >> loader.expected;
        loader.expected = std::clamp(loader.expected, 1.0, 60.0);
        scsynth = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    }

    void run() {
        double lastFull = 0, lastPoll = 0;
        bool first = true;
        drawn = now();
        introSince = panelSince = drawn + RIPPLE * .6;         // under the last rings
        startRipple(drawn);
        turnUntil = drawn + RIPPLE;
        while (!quit) {
            drawn = now();
            hold();
            if (drawn >= turnUntil) screen.lift();
            draw();
            bool full = now() - lastFull > 2 && !moving();       // repairs anything drawn over us
            screen.flush(full);
            screen.present(full);
            if (full) lastFull = now();
            if (first) stampFirstPicture();
            first = false;

            std::vector<pollfd> fds = {{0, POLLIN, 0}, {touch, POLLIN, 0}, {scsynth, POLLIN, 0}, {player.newsFrom(), POLLIN, 0}};
            for (const Device& d : devices) fds.push_back({d.fd, POLLIN, 0});
            // Smooth while something short moves, but at least a third of the time is for the others
            double until = moving() ? std::max(drawn + 1 / 60.0, now() + (now() - drawn) / 2) : now() + (dirtyKnob ? 0.03 : animating() ? 1 / 30.0 : now() < pressedUntil ? 0.08 : 0.25);
            if (grip.kind && finger.down && !finger.moved) until = std::min(until, std::max(grip.since + HOLD, now()) + .005);
            for (;;) {                              // news of notes to come needs no drawing yet
                const double next = std::min(until, nextLight()), wait = std::max(std::min(next, nextQuestion()) - now(), 0.0);
                int events = poll(fds.data(), nfds_t(fds.size()), int(std::ceil(wait * 1000)));
                if (events > 0 && fds[3].revents) { hearLights(); events--; }
                if (events) break;                  // or a signal
                if (now() >= nextQuestion()) ask();
                if (now() >= next) break;
            }
            if (fds[0].revents & POLLIN) keys();
            else if (fds[0].revents & (POLLHUP | POLLERR)) break;
            if (fds[1].revents & POLLIN) touched();
            for (size_t i = fds.size(); i-- > 4;) if (fds[i].revents) readDevice(i - 4);
            if (fds[2].revents & POLLIN) audioStatus();
            if (keysDown.count(0) && now() > keysDown[0].until) letGo(0);
            if (!started) checkLoading();
            if (now() - lastPoll > (audioRate ? 1 : 0.25)) {
                lastPoll = now();
                everySecond();
            }
            if (dirtyKnob && now() - lastKnobRun > 0.04) runKnob();
            if (loading && now() >= player.due()) land();
            goOff();
            if (cueing && now() >= player.cueDue()) enterScene();
        }
        save();
    }

private:
    Screen screen;
    Player player;
    string file;
    bool chime;

    int scroll = 0;
    int runs = 0;
    bool started = false;                     // the sound is up
    std::vector<Text> waiting;                // blocks run before that

    // The sound engine does not report progress while loading, so its bar follows
    // how long it took last time and only fills up when it is really done.
    struct { double expected = 6, begun = now(); bool done = false; } loader;

    struct Sent { string part; std::vector<Text> lines; };
    std::map<int, Sent> sent;                 // the code of recent runs
    std::vector<Light> lights;
    double drawn = 0;
    static constexpr double FLASH = 0.09;

    // The build-up at the start: a line sweeps down and leaves the code behind,
    // while a panel in place of the knobs draws waves as far as things have
    // loaded. The waves jump with the first notes, then the knobs take over.
    static constexpr double SWEEP = 0.9, FOLD = 0.35, KNOBS_IN = 0.7;
    static constexpr double RIPPLE = 1.7;     // how long the ripple at the start takes. The build-up starts under it
    static constexpr double TURN = 0.3, SLIDE = 0.22;      // another page, and the panel under the code
    double turnUntil = 0, panelMoved = -1e9, progressAt = now();
    int shownPage = 0;
    void startRipple(double from);
    void startTurn(bool fromRight);
    double rise(int i) const { return landing(part(drawn, knobsSince + i * 0.04, KNOBS_IN - 0.32)); }       // dials come up one after another
    double introSince = now(), panelSince = now(), knobsSince = 0, foldAt = 1e18, progress = 0;
    bool intro = true, panel = true;
    int chimeRun = 0, audioRate = 0;
    Canvas canvas;

    int pressed = -1;                         // the button to light up
    double pressedUntil = 0;
    std::map<Text, Message> messages;         // by the text of their block
    std::map<string, bool> playing;           // part -> silent, for any reason
    std::set<string> away;                    // the ones that are silent because the scene doesn't have them
    double cpu = -1, cpuTime = -10;
    static constexpr int MINUTE = 16;          // bars for the last minute
    std::array<float, MINUTE> loads{};
    int64_t loadAt = 0;

    int scsynth = -1, touch = -1;
    int touchMaxX = 799, touchMaxY = 1279;
    struct { bool down = false, fresh = false, moved = false, ours = false; int x = 0, y = 0, x0 = 0, y0 = 0; } finger;
    int fingerScroll = 0, dragKnob = -1;
    double dragAmount = 0;
    bool dirtyKnob = false;
    double lastKnobRun = 0;

    static constexpr int LEFT = 2, CODE = 4, TOP = 4, BAR = 11;     // BAR: how wide a dial is
    static constexpr int TABS[] = {4, 11};    // where the pages stand in the top bar
    static constexpr double BEAT = 0.12;          // how long its light is on
    Canvas header, footer;
    // The panel under the code can be put away. What stays of it is the line with its names.
    bool panelOn() const { auto it = settings.find("panel"); return page != CODE_PAGE || panel || it == settings.end() || it->second != "off"; }
    int knobTop() const {
        const int open = screen.rows - 11, shut = buttonTop() - 1;
        const double way = page == CODE_PAGE ? landing(part(drawn, panelMoved, SLIDE)) : 1;
        return int(std::lround(panelOn() ? shut + (open - shut) * way : open + (shut - open) * way));
    }
    // Whole lines of code go up to here. Half of the next one still shows, above
    // the line that closes the page, so that it is seen to go on.
    int codeBottom() const { return knobTop() - (panel && panelOn() ? 2 : 1); }
    int closingLine() const { return screen.oy + codeBottom() * screen.ch + screen.ch / 2 + 1; }
    void closeCode();
    void showPanel(bool on);
    int buttonTop() const { return screen.rows - 3; }
    int codeWidth() const { return screen.cols - CODE - 4; }      // up to the squares

    // A row of the screen: a line, or a piece of a long one. "left" is how much further in it
    // is shown, and "head" that it is a heading instead of the text of the line.
    struct Visual { int line, from, to, left = 0; bool head = false; };
    std::vector<Visual> layout;

    // ---- file

    void load();
    void save();
    string codeText() const;
    // ---- blocks

    bool blockAt(int at, Block& b) const;
    Text blockText(const Block& b) const;
    // The name of the part a block is, or nothing.
    static string partOf(const Text& t) { return Compiler::partName(plain(t.substr(0, t.find(U'\n')))); }

    size_t indentOf(const Block& b) const;
    Setting find(const Block& b, const Knob& knob) const;
    // ---- running code

    void evaluate(const Text& t, bool quietly = false);           // quietly: without starting the music
    Message noSound(const Text& block, const string& name) const;
    void keepSent(const Text& code, const string& part, int run);
    static void stampFirstPicture();
    static string loadTimesFile() { return string(getenv("HOME")) + "/logs/load-times"; }

    void checkLoading();
    void begin();
    void runBlock(int at);
    void toggle(int at);
    // Mute and solo are words in the code. What they and the scene mean together is worked out in hush().
    void hush();
    std::set<string> effectsOf(const Text& code, const std::vector<string>& sounds, const std::map<string, Text>& known) const;
    void tellEffects();                       // which parts use theirs, and who has to share
    string sharedNow;
    Playing left() const { Playing all; for (auto& p : playing) all[p.first] = away.count(p.first); return all; }
    bool quieted(const string& part) const { auto k = known.find(part); return away.count(part) || (k != known.end() && saysWord(k->second, U"mute")); }
    bool alone(const string& part) const { auto k = known.find(part); return !away.count(part) && k != known.end() && saysWord(k->second, U"solo"); }
    void writeWord(const string& part, const Text& word, bool on);
    void obeyWords();
    void replaceBlock(const Block& b, const Text& t);
    void playPause();
    void stopAll();

    // The code of everything that is known to the sound, by part, "synth NAME",
    // "scene NAME" or "tempo". The last one that played for 8 bars is the safe one.
    struct Version { std::map<string, Text> code; std::map<string, bool> playing; std::set<string> away; double tempo = 0; string scene; };
    std::map<string, Text> known;
    Version safe;
    double since = 0;                         // the bar of the last change

    static string nameOf(const Text& block);
    void settle();
    void backToSafety();
    // ---- lights

    void hearLights();
    static double flashEnd(const Light& l) { return l.start + std::min(FLASH, (l.end - l.start) / 2); }

    double nextLight() const;
    bool locate(const Light& l, int& at, int& shift) const;
    // ---- editing

    void undo(bool again = false);
    void skipAnimation();
    string keyBuffer;

    void keys();
    size_t key(const string& s);
    void keyPressed(const KeyPress& k);

    // ---- devices: the touchscreen, keyboards and controllers

    struct Device { int fd; string path; bool midi; KeyReader keys; MidiReader knobs; bool testKnob = false; };
    std::vector<Device> devices;
    std::map<string, string> settings;        // "keyboard" -> "de", "midi 21" -> "3"
    std::set<string> seen;                    // what was looked at in /dev/input

    static string settingsFile() { return string(getenv("HOME")) + "/.config/slop2/settings"; }
    void loadSettings();
    void saveSettings();
    void nextLayout();
    Text layoutName() const { auto it = settings.find("keyboard"); return U"keyboard " + decode(it == settings.end() ? "us" : it->second); }
    int layoutRow() const { return buttonTop() - 2; }        // on the page of the pieces, at the right
    void openDevices();
    void readDevice(size_t i);
    void controlTurned(int control, double place);
    // Only for testing, until real knobs are connected: see volumeKnob in devices.hpp.
    bool volumeKnob(const KeyPress& k);
    bool hasTestKnob() const { return std::any_of(devices.begin(), devices.end(), [](const Device& d) { return d.testKnob; }); }
    int chosenKnob = 0;                       // the one it turns, 0 without such a keyboard
    Clicks clicks;
    bool hasKeyboard() const { return std::any_of(devices.begin(), devices.end(), [](const Device& d) { return !d.midi; }); }

    // ---- the panel under the code: a part, the knobs or the keys

    static constexpr int PANEL_TABS = 23;      // where their names start
    // What can be touched, see touches.hpp
    bool sheet = false;                       // it is on the screen
    int touchesFor = 0, holdsTold = -1;
    int touchPage() const;
    void drawTouches(int left, int top, int wide);
    void showSheet(bool on);
    void drawSheet();
    void tellHold(const Text& t);
    void knowsHold();

    enum Panel { PART, KNOBS_VIEW, MIXER_VIEW, GLOBAL_VIEW, HELP_VIEW } view = PART;
    int heldKnob = 0;                         // the finger is on it
    static constexpr const char32_t* PANEL_NAMES[] = {U"part", U"knobs", U"mixer", U"global", U"help"};
    static int panelTab(int i) { int at = PANEL_TABS; for (int k = 0; k < i; k++) at += int(Text(PANEL_NAMES[k]).size()) + 2; return at; }

    // ---- the list of words while typing, and the view that explains them, see help.hpp

    static constexpr int OFFERS = 6;          // so many are shown at once
    struct { std::vector<Offer> all; int pick = 0; bool chosen = false; int line = 0, col = 0; Text was; int x = 0, y = 0, w = 0, rows = 0, from = 0; } offered;
    bool offering() const { return !offered.all.empty() && page == CODE_PAGE && offered.line == line && offered.col == col && line < int(lines.size()) && lines[size_t(line)] == offered.was; }
    void typed(char32_t c) { insert(c); offer(); }
    void typedBack() { const bool on = offering(); backspace(); if (on) offer(); }
    void offer();
    void takeOffer(int i);
    bool offerKey(int code);
    bool offerTap(int x, int y);
    void drawOffers(int cursorRow);

    struct Topic { string word, also, says; std::vector<string> examples; int group = -1; };
    string asked;                             // chosen from all words, until the cursor moves
    int askedGroup = -1, askedLine = -1, askedCol = -1, wordPage = 0;
    bool allWords = false;
    Panel viewBefore = PART;
    struct HelpSpot { enum Kind { ALL, GROUP, WORD, MORE, EXAMPLE, TOUCHES } kind; int x, y, w, h, index; string text; };
    std::vector<HelpSpot> helpSpots;
    Topic topic() const;
    void toggleHelp();
    void touchHelp();
    void useExample(const string& example, int group);
    void drawHelp();

    // ---- the faders, see mixer.hpp

    static constexpr int MIX = 101, FADERS = 16;
    static constexpr double LOUDEST = 1.5;    // the top of a fader
    struct Fader { string part; int line, x, w; };
    string mixed;                             // the part whose fader the finger is on
    int mixFrom = -1;
    double mixStart = 1, mixRun = 0;
    Text mixWas;                              // that part as it was run last
    std::vector<Fader> faders() const;
    int fadersTop() const { return screen.oy + (knobTop() + 1) * screen.ch + 12; }
    double loudness(const Loudness& l, const std::vector<Text>& code) const;
    void touchMixer();
    void turnMix();
    void runMix();
    void drawMixer();

    // ---- everything together, see global.hpp

    static constexpr int LOUD_BARS = 4, LOUD_STEPS = 32;     // what the picture of it shows
    std::array<float, LOUD_BARS * LOUD_STEPS> loud{};        // before the limiter, 1 is the most that fits
    int loudStep = 0;
    bool over = false;                        // it was more, and nobody has seen the lamp yet
    float squeezed = 0, dipping = 0;          // what the compressor takes away in dB, and how far parts are pushed down
    Text dialed;                              // the block as the dials wrote it last
    struct Lead { string part; int x, y, w; bool leads, dips; };

    bool globalShown() const;
    bool globalBlock(Block& b) const;
    static constexpr int DIP = 100;           // the dial for how long the dip is, next to those of GLOBALS
    struct Dip { Shape::Unit unit; int control = -1; Setting set; };
    bool dipLine(Dip& d) const;
    void turnDip(double amount);
    void turnGlobal(int k, double amount);
    void lead(const string& part);
    void noticeLead(const string& part, const Text& before);
    std::vector<Lead> leads() const;
    void touchGlobal(int row, int column);
    void hearLoudness(float peak, float taken, float dip);
    void drawGlobal();

    // One use of a knob in the code.
    struct Job { int knob, line; string part, word; KnobText text; };
    std::vector<Job> jobs(int from = 0, int to = INT32_MAX) const;
    bool writePlaces(int knob, bool undoable);
    void takePlaces(int from = 0, int to = INT32_MAX);
    void turnKnob(int knob, double place);

    // ---- scenes, parts and sounds on the code page, see strip.hpp

    static constexpr int STRIP = 72, MARKS = 12, MARKS_END = 730;      // where the strip and the marks are
    static constexpr int MENU_W = 116, MENU_H = 52, OWN = 45;
    static constexpr double HOLD = 0.45;      // so long a finger rests to hold something
    mutable std::vector<Text> shaped;         // what the shape is of
    mutable Shape itsShape;
    Canvas strip;
    struct Tile { string scene, key; int x, w; bool small; };
    // What the finger is on, and what it can do with something that it held.
    struct Grip { enum Kind { NOTHING, TILE, NAME, HEAD } kind = NOTHING; string name; double since = 0; int tile = -1; } grip;
    struct Menu { Shape::Kind kind = Shape::OTHER; string name; std::vector<string> items; int x = 0, y = 0; } menu;
    int headAt = -1;                          // open the sound of this line instead of the cursor's
    string headed, soundPart;                 // the sound that was opened so, and the part it was for

    const Shape& shape() const;
    bool hidden(int at, int cursor) const;
    void leaveScene();
    void move(int down, int right, bool extend = false);
    void home(bool extend = false) { move(0, 0, extend); col = 0; }
    void end(bool extend = false) { move(0, 0, extend); col = int(lines[size_t(line)].size()); }
    void backspace();
    void forwardDelete();
    bool here(Block& b) const;
    const Shape::Unit* unitAt(int at) const;
    std::vector<Text> codeOf(const Shape::Unit& u) const;
    Text headingOf(const Shape::Unit& u) const;
    int putAfter(const Shape::Unit* u, std::vector<Text> code);
    void putUnder(const string& part, std::vector<Text> code);
    bool soundTaken(const string& name) const;
    void copyUnit(const Shape::Unit& unit);
    void removeUnit(const Shape::Unit& unit);
    void writeUnit(const Shape::Unit& u, const std::vector<Text>& code);
    void changeScene(const string& scene, const std::vector<Text>& code, const Text& what);
    void toggleMark(const string& part, const string& scene);
    void carryTo(const string& part, const string& to);
    void newScene();
    void tidyUp();
    void ownCopy(const string& part);
    std::vector<Tile> tiles();
    int tileAt(int x, int y);
    void drawStrip();
    int markStep() const;
    int marksLeft() const;
    bool markAt(int x, int y, string& part, string& scene) const;
    void drawUnits();
    void take(int x, int y);
    void hold();
    void tapMenu(int x, int y);
    void openAt(int at);
    void drawGrip();
    void drawWhose();
    void tapWhose(int column);

    // ---- scenes, see scenes.hpp

    string scene;                             // the one that plays
    // The next one, until the bar where it starts.
    struct Cueing {
        string scene;
        Text text;
        std::vector<string> parts;
        std::map<string, Text> known;
        std::map<string, std::vector<string>> uses;
        double since = 0;
    };
    std::unique_ptr<Cueing> cueing;

    static string sceneOf(const Text& t);
    std::vector<std::pair<string, int>> sceneList() const;     // and the line where each starts
    static std::map<string, Change> changesOf(const Scene& s);
    void goScene(int at);
    void startScene(const Text& t, const Program& p);
    void enterScene();
    double cueAmount() const;

    // ---- the squares at the right, each next to a knob

    static constexpr int SQUARES = 4, SQUARE = 48, SQUARE_X = 752;
    static int squareY(int knob) { return 177 + (knob - 1) * 190; }      // its middle
    int square = 0, tapped = 0;               // under the finger, and tapped before
    bool pulling = false;                     // a line from it
    double tappedAt = 0, scrolledAt = 0;
    std::array<double, Knobs::COUNT + 1> turnedAt{};

    struct Plug { Block block; Socket socket; Text why; };
    int squareAt(int x, int y) const;
    bool connected(int knob) const;
    bool squareFinger();
    bool plugAt(int x, int y, Plug& p) const;
    void follows(const Text& before, const Text& after);
    void plug(int knob, const Plug& p);
    void unplug(int knob);
    bool rowOf(int at, size_t column, int& row, int& left) const;
    void drawSquares();
    void pullAlong();

    struct Down { std::shared_ptr<const Key> key; double until = 1e18; };
    std::map<int, Down> keysDown;             // by number, 0 for one from a terminal
    std::map<Text, std::shared_ptr<const Key>> keyCache;
    std::vector<double> taps;
    string cameBack;                          // the part that solo brought into a scene without it

    struct KeyJob { std::shared_ptr<const Key> key; int line; };    // no key when it has a mistake
    std::map<int, KeyJob> programmed();
    void playKey(int number, bool down, int as = -1);
    void letGo(int number);
    void solo(const string& part);
    void tapTempo();
    void drawDial(int c, int row, double amount, bool middle, Colour colour, const string& low, const string& what, const string& high, double moved = -1);
    void drawNoDial(int c, int row);
    void drawSoundLine(int from, int to);
    void drawAround(const Block* current);

    // Mistakes float over the code. A tap takes one away.
    struct Tip { Text block; int x, y, w, h; };
    std::vector<Tip> tips;
    void drawTips(int cursorRow);

    // Light that runs down through a part once, when it is run by hand.
    static constexpr double BEAM = 0.5;
    struct { Text block; double since = -1e9; } beam;
    void launch(int at);

    double heldSince = 0;                     // of the pause, or 0

    // ---- what the sound engine says about the sound

    static constexpr int POINTS = 512;
    std::array<float, 12> levels{};           // how loud each orbit is
    std::array<float, 13> chosen{};
    std::vector<float> wave;
    std::array<float, POINTS / 2> spectrum{};      // of the wave, 0 to 1
    void analyse();
    double heardAround(double hz) const;
    std::map<string, std::vector<string>> uses;    // part -> its sounds
    int written = 0;
    double peak = 0, loudAt = -1e9, askedAt = 0, chosenAt = 0;

    bool listening() const;
    double nextQuestion() const;
    void choose();
    void ask();
    void tellEngine(const std::string& m) const;
    static void oscWord(std::string& m, uint32_t v) { v = htonl(v); m.append(reinterpret_cast<char*>(&v), 4); }
    bool hearMeters(const uint8_t* p, size_t n);
    template <class Fill> bool trace(const Fill& fill, int x, int middle, int width, int high, int thick, uint32_t colour) const;
    void drawPanelTabs();

    // ---- touch

    void openTouch();
    void touched();
    void fingerFrame();
    void press(int button);
    void turnPage(int to);
    void tap(int row, int column);
    void turn(int k, double amount);
    void runKnob();
    // ---- once a second

    void everySecond();
    void audioStatus();
    // ---- the sound page: one synth as modules and wires

    enum Page { CODE_PAGE, SOUND_PAGE, FILES_PAGE, LIBRARY_PAGE } page = CODE_PAGE;
    bool wantSound = false;                   // open it when the start is over
    Patch patch;                              // the synth on the page, empty without one
    string selected;                          // a module of it
    Schematic schematic;
    Canvas board;
    std::vector<Hit> hits;                    // its notes
    std::set<string> synths;                  // known to the sound engine
    int picking = 0;                          // choosing a module to add, on this page of them
    // The sound of a part that is not made of modules yet. It is shown as if it
    // were, and only the first change writes it into the code.
    struct Draft { string part, sound, n; };
    Draft draft, origin;                      // origin: what the patch was before that
    string alsoRun;                           // a part to run with the synth
    int knobPage = 0, dragSlot = -1;
    string dragFrom;                          // a wire being pulled from here
    Text hint;
    double hintUntil = 0;

    static constexpr int BOARD = 3, BOARD_ROWS = 28;
    int nameRow() const { return BOARD + BOARD_ROWS; }

    void say(const Text& t) { hint = t; hintUntil = now() + 4; }

    static string synthOf(const Text& t);
    std::vector<string> synthNames() const;
    bool findSynth(const string& name, Block& b) const;
    bool showSynth(const string& name);
    // ---- sounds that are not made of modules yet

    using Word = SoundWord;
    std::vector<SoundText> soundTexts(const Block& b) const { return ::soundTexts(lines, b.first, b.last); }
    std::vector<Draft> draftsOf(const Block& b) const;
    std::vector<Draft> drafts() const;
    bool findPart(const string& part, Block& b) const;
    bool plainSetting(int i, size_t indent, string& control, double& number) const;
    std::vector<int> movedLines(const Block& b, std::map<string, double>& values) const;
    string freeName(string wanted) const;
    bool showDraft(const Draft& d);
    void keepDraft();
    void warnOfPart(const Dial& d);
    void openSound();
    void closeSound();
    void writeSynth();
    void runSynth();
    void changePatch() {                       // after remember()
        writeSynth();
        runKnob();
        if (quiet()) strike();
    }

    void newSynth();
    void strike(double key = -1);

    // The keys at the foot of the page: which notes play, and to try some. They can be put away.
    static constexpr int PIANO = 1112, WHITE = 28;     // where they start, and how many white ones
    Canvas piano;
    int pianoFrom = 36, pianoKey = -1;        // its first note, and the one under the finger
    double pianoMoved = 0;
    int pianoRow() const { return (PIANO - screen.oy) / screen.ch; }
    bool pianoOn() const { auto it = settings.find("piano"); return it == settings.end() || it->second != "off"; }
    int perPage() const { return pianoOn() ? 4 : 8; }  // dials
    int pianoAt(int x, int y) const;
    void drawPiano();
    bool quiet() const;
    Live live() const;
    void removeModule();
    void join(const string& from, const string& to, int dial = -1);
    // ---- its knobs

    struct Slot { size_t dial; int follow; };  // follow: which of the dial's wires, or -1 for the dial

    std::vector<Slot> slots() const;
    int slotAt(int row, int column) const;
    static const std::vector<string>& sampleNames();
    static const std::vector<string>& choicesOf(const Dial& d) { return d.choices.empty() ? sampleNames() : d.choices; }

    double slotAmount(const Slot& s) const;
    void turnSlot(const Slot& s, double amount);
    static string joinLines(const std::vector<string>& all);
    // ---- touching it

    int boardX() const { return finger.x - screen.ox; }
    int boardY() const { return finger.y - screen.oy - BOARD * screen.ch; }

    void soundFinger(int row, int column);
    void soundTap(int row, int column, int slot);
    // ---- adding a module

    std::vector<const Kind*> choices() const;
    static constexpr int PICK_W = 226, PICK_X = 20, PICK_Y = 64, PICK_STEP_X = 266;
    int pickStep() const { return picking == 2 ? 60 : 104; }
    int pickHeight() const { return picking == 2 ? 50 : 84; }

    int choiceAt(int x, int y) const;
    void addModule(const string& word);
    // ---- drawing it

    struct Name { string synth; Text text; int from, row; Draft draft; };

    std::vector<Name> names() const;
    void drawSound();
    void drawScope();
    void drawNames();
    void drawChoices();
    void drawSlots(const Live& l);
    // ---- the scanner: a sample as a landscape

    bool scanning = false;                    // it is open, on the sound page
    struct Pick { string name; int n = 0; } look;     // the sample to see, not always the one in use
    std::map<string, Landscape> landscapes;
    static constexpr double AFTERGLOW = 0.8;
    std::array<double, 16> padAt{};           // when each step last played
    // Small pictures for the list, made one at a time beside everything else.
    using Outline = std::vector<float>;
    std::map<string, Outline> outlines;
    std::future<Outline> outlining;
    string outlined;
    const Outline* outline(const string& name, int n);
    int pieces = 8, picked = -1;
    struct Heard { double start = -1e9, from = 0, to = 1; } heard;     // the last try
    double heardAt = 0;
    Scanner::Zone dragEnd = Scanner::NOTHING;
    int dragList = -1;                        // 0: the folders, 1: the numbers
    Pick dragLook;

    const Module* sampleModule() const;
    static int countOf(const string& name) { return int(sampleFiles(name).size()); }

    bool inUse() const;
    void lookAtModule();
    const Landscape& landscape();
    double pieceFrom() const { return inUse() ? sampleModule()->dials[3].value : 0; }
    double pieceTo() const { return inUse() ? std::max(sampleModule()->dials[4].value, pieceFrom() + .001) : 1; }

    void tryOut(double from, double to);
    void tryPiece(int k);
    string playingPart() const;
    // ---- steps, which are a line like "slice 8 0 3 ~ 2" in the part

    struct Steps {
        int line = -1, pieces = 0;
        std::vector<int> all = std::vector<int>(16, -1);
        std::vector<std::pair<int, int>> words;                // from and to of each in the line
        bool byHand = false;                                   // more than steps can show
    };

    Steps readSteps(const Block& b) const;
    static Text writeSteps(int pieces, std::vector<int> all);
    void runPart(const string& part);
    string newPart(const string& wanted, const string& sound);
    void setStep(int i);
    void cutInto(int n);
    void useLook();
    // ---- touching it

    void scanFinger(int row, int column);
    bool unheard = false;                     // passed by without playing

    void tryLook() { unheard = false; tryOut(pieceFrom(), pieceTo()); }

    int indexOf(int list) const;
    void step(const Pick& from, int list, int by, bool aloud);
    void scanName(int row, int column);
    // ---- drawing it

    ScanView scanView();
    struct Item { Text text; int from, index; };

    std::vector<Item> items(int list) const;
    void drawScan();
    // ---- the library, see library_page.hpp

    inline static const string YOURS = "yours";
    static constexpr const char* KINDS[] = {"beats", "melodies", "sounds", "samples", "pieces"};
    static constexpr int KIND_AT[] = {2, 10, 21, 30, 40};
    static constexpr int PARTS_Y = 350, ROWS_Y = 404, MOVES_Y = 1048;
    int shelfKind = Idea::BEAT;                // what is shown of it
    string family = "kick", target, chosenIdea;      // the part it is for, and "family/name" of the choice
    bool byHand = false;                      // the part was chosen with a tap
    std::vector<Idea> kept;                   // your own
    int ideaPage = 0, codeScroll = 0;
    bool renaming = false;
    std::map<string, std::vector<Dot>> pictures;
    std::pair<string, std::vector<Dot>> rolled;
    // The piece as it was before something was tried.
    struct Trial {
        std::vector<Text> lines;
        int line, col;
        std::map<string, Text> known;
        std::map<string, bool> playing;
        Player::State state;
        double changed;
        std::set<string> parts, shown;        // heard in another way, and written in another way
    };
    std::unique_ptr<Trial> trial;
    struct Area { enum Kind { FAMILY, IDEA, MORE, PART_NAME, STEP, NO_STEPS, ROLL, CODE, END, MOVE, EDIT } kind; int index; string name; int x, y, w, h, line = 0; };

    static int perIdeaPage(size_t n) { return n > 8 ? 7 : 8; }
    void findHome();
    string keptFolder(int kind) const;
    void listKept();
    std::vector<string> families() const;
    std::vector<const Idea*> shown() const;
    const std::vector<Dot>& pictureOf(const Idea& i);
    string familyOf(const string& part) const;
    std::vector<Text> partCode(const string& part) const;
    void openLibrary();
    void showKind(int kind);
    void leaveLibrary();
    void beginTrial();
    void hear(const std::set<string>& parts);
    void dropTrial();
    void takeTrial();
    void putPart(const string& name, const std::vector<Text>& code);
    void putSound(const Idea& i);
    string partFor(const string& family, bool melody);
    std::vector<Text> partOfTrial(const string& part) const;
    void tryIdea(const Idea& i);
    void tryMove(Move m);
    void editSound();
    void changeTarget(const string& part, const std::vector<Text>& code);
    void tapStep(const string& part, int i);
    void tapLine(const string& part, int group);
    static bool canSwitch(const Group& g);
    void keepIdea();
    const Idea* ownIdea() const;
    void removeIdea();
    void finishRenaming();
    std::vector<Area> libraryPlaces() const;
    std::vector<string> shownParts() const;
    bool libraryKey(int code, char32_t sign);
    void libraryFinger();
    void libraryTap(const Area& p);
    void drawKinds();
    void drawLibrary();
    // ---- the files page: the pieces, and the takes of each, see shelf.hpp

    Shelf shelf;
    string piece;                             // the one that is open
    bool noteOpen = false;                    // write that down
    std::vector<Shelf::Piece> pieceList;      // the open one first
    struct Choice { string piece; int take = 0; } choice;      // take 0: the piece as it is
    // What is on its way, until the bar where it starts.
    struct Loading {
        string piece, label;
        std::vector<Text> lines;
        Playing playing;
        std::set<string> away;
        string scene;
        std::map<string, Text> known;
        std::map<string, std::vector<string>> uses;
        std::map<Text, Message> messages;
        std::set<string> synths;
        double since = 0;
    };
    std::unique_ptr<Loading> loading;
    struct Before { string piece, code; Playing playing; string scene; };
    std::unique_ptr<Before> before;           // what undo brings back

    void findPiece();
    void listPieces();
    void keepTake();
    void bring(const Choice& c);
    void arriveWith(const string& name, const string& code, Playing state, string itsScene, const string& label);
    void land();
    void takeBack();
    void newPiece();

    bool naming = false, allTakes = false;
    string newName;
    void finishNaming();

    // What was removed last. Undo brings it back.
    Shelf::Moves removed;
    bool removable() const { return !naming && !loading && (choice.take || choice.piece != piece); }
    void removeChoice();
    string removeLabel() const { return "remove " + (choice.take ? "take " + std::to_string(choice.take) : choice.piece); }

    // A USB stick, see stick.hpp
    string stick;                             // "/dev/sda1" while there is one
    std::future<string> errand;               // it is written or read
    void useStick(bool out);

    enum SpotKind { PIECE, TAKE, OLDER, NEW, STICK_OUT, STICK_IN, NO_STICK };
    struct Spot { SpotKind kind; int piece, take, x, y, w, h; };      // on the canvas, before scrolling
    static constexpr int SHELF_ROWS = 30, TAKES = 6;
    Canvas shelfView;
    int shelfScroll = 0;
    std::vector<Spot> spots() const;
    void showChoice();
    bool shelfKey(int code, char32_t sign);
    void shelfFinger();
    void shelfTap(int x, int y);
    static string when(time_t at);
    static std::vector<string> partsIn(const string& code);
    static Playing heardIn(const Shelf::Take& t);
    void drawShelf();
    // ---- drawing

    void arrange();
    void draw();
    void drawHeader();
    void drawButtons(const string& part);
    static void uncoverFromLeft(Canvas& c, double amount);
    std::pair<double, double> beat() const;
    // ---- turning it off, see power.hpp

    enum { STAYING, ASKING, GOING, GONE } leaving = STAYING;
    bool mayLeave = false;
    double leftAt = 0;
    static constexpr int POWER_X = 742;       // its sign in the top bar
    void askOff();
    void stay();
    void leave();
    void goOff();
    bool leaveKey(int code);
    bool leaveFinger();
    void drawLeaving();
    // ---- the build-up

    bool animating() const, moving() const;
    static double part(double t, double from, double length) { return std::clamp((t - from) / length, 0.0, 1.0); }

    void sweep();
    double jump() const;
    void drawPanel();
    void drawWaves(int left, int top, int width, int height, double kick);
    void drawStates(int left, int top, double t);
    void drawKnobs(const Block* b);
    void drawTurned();
};

#include "play.hpp"
#include "devices.hpp"
#include "menus.hpp"
#include "meters.hpp"
#include "finder.hpp"
#include "code_page.hpp"
#include "strip.hpp"
#include "connect.hpp"
#include "panel.hpp"
#include "scenes.hpp"
#include "sound_page.hpp"
#include "scan_page.hpp"
#include "files_page.hpp"
#include "library_page.hpp"
#include "global.hpp"
#include "mixer.hpp"
#include "power.hpp"
#include "touches.hpp"
#include "help.hpp"
#include "intro.hpp"
