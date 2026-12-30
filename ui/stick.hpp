// A USB stick: a copy of everything goes onto it, and what is on it comes back.
//
//   slop2/2026-12-30 14.05/    all pieces, their takes and what is yours in the library
//
// Every copy is a folder of its own, so none is ever written over. While it is
// being made it is called "... unfinished". Coming back never replaces anything:
// a piece that is different here comes as a take of the one that is here.
//
// The Pi lets its user connect a stick after bench/10-from-the-screen.sh.

#pragma once

#include "shelf.hpp"

#include <filesystem>

// "/dev/sda1", or nothing when there is none.
inline std::string findStick() {
    auto within = [](const std::string& folder, const std::string& start) {
        std::string first;
        DIR* d = opendir(folder.c_str());
        while (const dirent* e = d ? readdir(d) : nullptr) {
            const std::string s = e->d_name;
            if (s.compare(0, start.size(), start) == 0 && (first.empty() || s < first)) first = s;
        }
        if (d) closedir(d);
        return first;
    };
    const std::string disk = within("/sys/block", "sd");
    if (disk.empty()) return "";
    const std::string part = within("/sys/block/" + disk, disk);
    return "/dev/" + (part.empty() ? disk : part);
}

inline std::string answerOf(const std::string& command) {
    std::string all;
    FILE* f = popen((command + " 2>&1").c_str(), "r");
    char some[256];
    while (f && fgets(some, sizeof some, f)) all += some;
    if (f) pclose(f);
    return all;
}

// Where it is in the tree of folders, or nothing.
inline std::string placeOf(const std::string& device) {
    std::ifstream in("/proc/mounts");
    std::string what, where;
    for (std::string l; std::getline(in, l);) {
        std::istringstream words(l);
        words >> what >> where;
        if (what != device) continue;
        std::string plain;                     // a space is written as \040
        for (size_t i = 0; i < where.size(); i++)
            if (where[i] == '\\' && i + 3 < where.size()) { plain += char(strtol(where.substr(i + 1, 3).c_str(), nullptr, 8)); i += 3; }
            else plain += where[i];
        return plain;
    }
    return "";
}

namespace files = std::filesystem;

// Every file that ends in .slop, in all folders. How many, or -1 when it didn't work.
inline int copyAll(const std::string& from, const std::string& to) {
    std::error_code bad;
    int count = 0;
    files::create_directories(to, bad);
    if (bad) return -1;
    for (files::recursive_directory_iterator it(from, bad), end; !bad && it != end; it.increment(bad)) {
        const std::string path = it->path().string(), target = to + path.substr(from.size());
        if (!it->is_regular_file() || it->path().extension() != ".slop") continue;
        files::create_directories(files::path(target).parent_path(), bad);
        if (bad) return -1;
        const std::string text = Shelf::read(path);
        if (!writeWhole(target, text) || Shelf::read(target) != text) return -1;
        count++;
    }
    return bad ? -1 : count;
}

struct Came { int pieces = 0, takes = 0, ideas = 0; bool failed = false; };

// Adds what is there and not here.
inline Came bringAll(const std::string& from, const std::string& to) {
    Came came;
    const Shelf there{from}, here{to};
    auto put = [&](const std::string& path, const std::string& text) { const bool ok = writeWhole(path, text); came.failed = came.failed || !ok; return ok; };
    auto newTake = [&](const std::string& name, const std::string& text) {
        const std::vector<Shelf::Take> all = here.takes(name);
        for (const Shelf::Take& t : all) if (Shelf::read(here.path(name, t.number)) == text) return;
        mkdir((to + "/takes").c_str(), 0755);
        mkdir(here.takesOf(name).c_str(), 0755);
        came.takes += put(here.path(name, all.empty() ? 1 : all.back().number + 1), text);
    };
    for (const std::string& name : Shelf::names(from)) {
        if (!Shelf::named(name)) continue;
        const std::string code = Shelf::read(there.path(name));
        const bool known = Shelf::there(here.path(name));
        if (!known) came.pieces += put(here.path(name), code);
        for (const Shelf::Take& t : there.takes(name)) newTake(name, Shelf::read(there.path(name, t.number)));
        if (!known || Shelf::read(here.path(name)) == code) continue;
        const std::vector<Shelf::Take> all = here.takes(name);
        if (std::none_of(all.begin(), all.end(), [&](const Shelf::Take& t) { return t.code == code; })) newTake(name, Shelf::closed(code, {}));
    }
    std::error_code bad;
    for (files::directory_iterator it(from + "/library", bad), end; !bad && it != end; it.increment(bad)) {
        const std::string kind = it->path().filename().string(), folder = to + "/library/" + kind;
        if (!it->is_directory() || kind == "removed") continue;
        for (const std::string& name : Shelf::names(it->path().string())) {
            const std::string code = Shelf::read(it->path().string() + "/" + name + ".slop");
            std::string free = name;
            bool same = false;
            for (int k = 2; !same && Shelf::there(folder + "/" + free + ".slop"); k++) {
                same = Shelf::read(folder + "/" + free + ".slop") == code;
                if (!same) free = name.substr(0, Shelf::LONGEST - 4) + " " + std::to_string(k);
            }
            if (same) continue;
            mkdir((to + "/library").c_str(), 0755);
            mkdir(folder.c_str(), 0755);
            came.ideas += put(folder + "/" + free + ".slop", code);
        }
    }
    return came;
}

// The newest whole copy on it, or nothing.
inline std::string newestCopy(const std::string& stick) {
    std::string newest;
    std::error_code bad;
    for (files::directory_iterator it(stick + "/slop2", bad), end; !bad && it != end; it.increment(bad)) {
        const std::string name = it->path().filename().string();
        if (it->is_directory() && name.find("unfinished") == std::string::npos && name > newest) newest = name;
    }
    return newest.empty() ? "" : stick + "/slop2/" + newest;
}

// ---- both take a while, and say what came of it

inline std::string withStick(const std::string& device, const std::function<std::string(const std::string&)>& job) {
    std::string place = placeOf(device), said;
    if (place.empty()) {
        said = answerOf("udisksctl mount --no-user-interaction -b " + device);
        place = placeOf(device);
    }
    if (place.empty())                         // nothing to let go of
        return said.find("NotAuthorized") != std::string::npos || said.find("not found") != std::string::npos ? "the Pi may not use sticks yet. Run bench/10-from-the-screen.sh once" : "that stick can't be read";
    const std::string says = job(place);
    answerOf("udisksctl unmount --no-user-interaction -b " + device);
    return says + (placeOf(device).empty() ? ". You can pull it out" : ". Don't pull it out yet, it is still busy");
}

inline std::string copyToStick(const std::string& device, const std::string& folder) {
    return withStick(device, [&](const std::string& stick) -> std::string {
        char name[32];
        const time_t today = time(nullptr);
        tm at{};
        localtime_r(&today, &at);
        strftime(name, sizeof name, "%Y-%m-%d %H.%M", &at);
        std::string to = stick + "/slop2/" + name;
        for (int k = 2; Shelf::there(to); k++) to = stick + "/slop2/" + name + " " + std::to_string(k);
        const int count = copyAll(folder, to + " unfinished");
        if (count < 0 || ::rename((to + " unfinished").c_str(), to.c_str()) != 0) return "that didn't work, the stick may be full";
        return std::to_string(count) + " files are on the stick";
    });
}

inline std::string bringFromStick(const std::string& device, const std::string& folder) {
    return withStick(device, [&](const std::string& stick) -> std::string {
        const std::string from = newestCopy(stick);
        if (from.empty()) return "there is no copy on this stick";
        const Came c = bringAll(from, folder);
        if (c.failed) return "the card can't be written";
        std::string all;
        auto count = [&](int n, const std::string& what) { if (n) all += (all.empty() ? "" : ", ") + std::to_string(n) + " " + what + (n > 1 ? "s" : ""); };
        count(c.pieces, "piece");
        count(c.takes, "take");
        count(c.ideas, "idea");
        return all.empty() ? "everything on it is here already" : all + " came back";
    });
}
