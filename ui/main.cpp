// slop2 UI: a live-coding editor drawn as an amber text grid on the framebuffer.
//
// It reads the code with language.hpp and plays it with player.hpp, takes keys
// from its terminal (a console, or SSH through tmux) and reads the touchscreen
// directly.
//
// Usage: ui SESSION_FILE [--chime]
//        ui --play FILE SECONDS     without a screen, for tests
//        ui --readahead LIST
//        ui --console     on the Pi's own console, see bench/07-ui.sh

#include "app.hpp"

#include <linux/kd.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <termios.h>

// ---------------------------------------------------------------- Main

static termios savedTerminal;

// Holds the Pi's own console in graphics mode, so that it stops drawing over
// the UI, and passes a USB keyboard on to the UI's tmux session.
static int console() {
    if (ioctl(0, KDSETMODE, KD_GRAPHICS) != 0) die("cannot take over the console");
    while (system("tmux has-session -t ui 2>/dev/null") != 0) usleep(200000);
    int status = system("tmux attach -t ui");
    ioctl(0, KDSETMODE, KD_TEXT);
    return status != 0;
}

// Asks for all files in a list to be read into memory, in that order. The card
// is about three times faster that way than when programs ask bit by bit.
static int readAhead(const char* list) {
    std::ifstream in(list);
    string path;
    while (std::getline(in, path)) {
        int fd = open(path.c_str(), O_RDONLY);
        if (fd < 0) continue;
        posix_fadvise(fd, 0, 0, POSIX_FADV_WILLNEED);
        close(fd);
    }
    return 0;
}

// Plays every part of a file without a screen, for tests, and tells how much
// time was left for the note that was sent the latest.
static int playFile(const char* path, double seconds) {
    std::ifstream in(path);
    std::vector<std::vector<string>> blocks;
    for (string l; std::getline(in, l);) {
        if (blocks.empty() || (!l.empty() && l[0] != ' ')) blocks.push_back({});
        blocks.back().push_back(l);
    }
    double begun = Player::now();
    Player player;
    for (auto& b : blocks) {
        try {
            Program p = Compiler::compile(b);
            if (p.tempo > 0) player.tempo(p.tempo);
            if (p.patch) { player.synth(measured(*p.patch)); usleep(200000); }
            if (!p.part.empty()) player.play(p.part, p.pattern, 1);
        } catch (const Mistake& m) {
            fprintf(stderr, "%s: %s\n", b[size_t(m.line)].c_str(), m.text.c_str());
            return 1;
        }
    }
    printf("read in %.1f ms\n", (Player::now() - begun) * 1000);
    size_t lit = 0;
    for (double end = Player::now() + seconds; !quit && Player::now() < end; usleep(50000)) lit += player.lights().size();
    timespec used{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &used);
    printf("least time left %.0f ms, lights %zu, %.2f%% of a core\n", -player.worst() * 1000, lit,
           (double(used.tv_sec) + double(used.tv_nsec) / 1e9) / (Player::now() - begun) * 100);
    for (auto& t : player.troubles()) printf("%s: %s\n", t.first.c_str(), t.second.c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 4 && string(argv[1]) == "--play") {
        signal(SIGTERM, [](int) { quit = 1; });
        return playFile(argv[2], atof(argv[3]));
    }
    if (argc == 3 && string(argv[1]) == "--readahead") return readAhead(argv[2]);
    if (argc == 2 && string(argv[1]) == "--console") return console();
    if (argc < 2) {
        fprintf(stderr, "Usage: %s SESSION_FILE [--chime]\n", argv[0]);
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    for (int s : {SIGTERM, SIGHUP, SIGINT}) signal(s, [](int) { quit = 1; });
    if (isatty(0)) {
        tcgetattr(0, &savedTerminal);
        atexit([] { tcsetattr(0, TCSANOW, &savedTerminal); });
        termios raw = savedTerminal;
        cfmakeraw(&raw);
        tcsetattr(0, TCSANOW, &raw);
        printf("\033[2J\033[HWhat you type here goes to the slop2 screen.\r\n\r\n"
               "Ctrl+E run    Ctrl+T mute   Ctrl+P play and pause   Alt+. stop    Ctrl+R back to safety\r\n"
               "Ctrl+Z undo   Ctrl+Y redo   Ctrl+O sound   Ctrl+N scan   Ctrl+L library   Ctrl+K keep   Ctrl+F files   Ctrl+S keep a take\r\n"
               "F2 to F12 scenes and your own keys\r\n"
               "\r\n"
               "Leave with Ctrl+B, then D.\r\n");
        fflush(stdout);
    }
    App(argv[1], argc > 2 && string(argv[2]) == "--chime").run();
}
