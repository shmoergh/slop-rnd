// The pieces on the card, and the takes of each. Everything is a text file:
//
//   nightshift.slop            a piece, saved while you type
//   takes/nightshift/3.slop    how it was at one moment, never changed afterwards
//   .open                      the name of the piece that is open
//
// The first line of a take says which parts played: "# playing kick hats, muted bass, scene intro".

#pragma once

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Either all of the new text is in the file afterwards, or still all of the old one.
inline bool writeWhole(const std::string& path, const std::string& text) {
    const std::string temporary = path + ".new";
    {
        std::ofstream out(temporary);
        out << text;
        out.flush();
        if (!out) return false;
    }
    const int fd = open(temporary.c_str(), O_RDONLY);
    if (fd >= 0) { fsync(fd); close(fd); }
    return rename(temporary.c_str(), path.c_str()) == 0;
}

using Playing = std::map<std::string, bool>;   // part -> muted

class Shelf {
public:
    struct Take { int number = 0; time_t at = 0; std::string code; Playing playing; std::string scene; };
    struct Piece { std::string name; time_t at = 0; std::string code; std::vector<Take> takes; };    // the newest take is the last

    std::string folder = ".";

    std::string path(const std::string& name) const { return folder + "/" + name + ".slop"; }
    std::string takesOf(const std::string& name) const { return folder + "/takes/" + name; }
    std::string path(const std::string& name, int take) const { return takesOf(name) + "/" + std::to_string(take) + ".slop"; }

    // Letters, digits, spaces, - and _. Anything else in the folder is not a piece.
    static bool letter(char c) { return isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_'; }
    static bool named(const std::string& s) {
        return !s.empty() && s.size() <= LONGEST && s.front() != ' ' && s.back() != ' ' && std::all_of(s.begin(), s.end(), letter);
    }
    static constexpr size_t LONGEST = 20;

    static bool there(const std::string& path) { return access(path.c_str(), F_OK) == 0; }
    static std::string read(const std::string& path) {
        std::ifstream in(path);
        std::stringstream all;
        all << in.rdbuf();
        return all.str();
    }

    // The newest first.
    std::vector<Piece> pieces() const {
        std::vector<Piece> all;
        for (const std::string& name : names(folder)) if (named(name)) all.push_back({name, changed(path(name)), read(path(name)), takes(name)});
        std::sort(all.begin(), all.end(), [](const Piece& a, const Piece& b) { return a.at != b.at ? a.at > b.at : a.name < b.name; });
        return all;
    }
    std::vector<Take> takes(const std::string& name) const {
        std::vector<Take> all;
        for (const std::string& n : names(takesOf(name))) {
            if (n.empty() || n.size() > 6 || !std::all_of(n.begin(), n.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
            Take t{atoi(n.c_str()), changed(path(name, atoi(n.c_str()))), "", {}, ""};
            t.code = open(read(path(name, t.number)), t.playing, &t.scene);
            all.push_back(t);
        }
        std::sort(all.begin(), all.end(), [](const Take& a, const Take& b) { return a.number < b.number; });
        return all;
    }

    // Keeps it as a new take, unless there is one just like it. Its number, or 0 when it can't be written.
    int keep(const std::string& name, const std::string& code, const Playing& playing, const std::string& scene = "") const {
        const std::string all = closed(code, playing, scene);
        const std::vector<Take> before = takes(name);
        for (auto t = before.rbegin(); t != before.rend(); ++t) if (read(path(name, t->number)) == all) return t->number;
        mkdir((folder + "/takes").c_str(), 0755);
        mkdir(takesOf(name).c_str(), 0755);
        const int number = before.empty() ? 1 : before.back().number + 1;
        return writeWhole(path(name, number), all) ? number : 0;
    }

    static std::string closed(const std::string& code, const Playing& playing, const std::string& scene = "") {
        std::string on, off;
        for (auto& p : playing) (p.second ? off : on) += " " + p.first;
        return "# playing" + (on.empty() ? " nothing" : on) + (off.empty() ? "" : ", muted" + off) + (scene.empty() ? "" : ", scene " + scene) + "\n" + code;
    }
    // The code of a take, which parts played, and in which scene.
    static std::string open(const std::string& all, Playing& playing, std::string* scene = nullptr) {
        playing.clear();
        if (scene) scene->clear();
        if (all.compare(0, 10, "# playing ") != 0) return all;
        const size_t end = std::min(all.find('\n'), all.size());
        std::istringstream in(all.substr(10, end - 10));
        std::string list = "playing";
        for (std::string word; in >> word;) {
            const bool last = word.back() == ',';
            if (last) word.pop_back();
            if (list == "scene") { if (scene) *scene = word; }
            else if (word != "nothing") playing[word] = list == "muted";
            if (last) in >> list;
        }
        return all.substr(std::min(end + 1, all.size()));
    }

    bool rename(const std::string& from, const std::string& to) const {
        if (!named(to) || there(path(to)) || there(takesOf(to)) || ::rename(path(from).c_str(), path(to).c_str()) != 0) return false;
        ::rename(takesOf(from).c_str(), takesOf(to).c_str());
        return true;
    }

    // Out of the way but not lost: it goes to the folder "removed". A take, or a
    // piece with all of its takes. Tells what went where, or nothing.
    using Moves = std::vector<std::pair<std::string, std::string>>;
    Moves remove(const std::string& name, int take) const {
        const std::string bin = folder + "/removed", takes = bin + "/takes";
        mkdir(bin.c_str(), 0755);
        mkdir(takes.c_str(), 0755);
        if (take) mkdir((takes + "/" + name).c_str(), 0755);
        Moves all;
        for (int k = 1; all.empty(); k++) {
            const std::string more = k > 1 ? " " + std::to_string(k) : "";
            if (take) all = {{path(name, take), takes + "/" + name + "/" + std::to_string(take) + more + ".slop"}};
            else all = {{path(name), bin + "/" + name + more + ".slop"}, {takesOf(name), takes + "/" + name + more}};
            if (!take && !there(takesOf(name))) all.pop_back();
            if (std::any_of(all.begin(), all.end(), [](auto& m) { return there(m.second); })) all.clear();
        }
        for (size_t i = 0; i < all.size(); i++)
            if (::rename(all[i].first.c_str(), all[i].second.c_str()) != 0) { while (i-- > 0) ::rename(all[i].second.c_str(), all[i].first.c_str()); return {}; }
        return all;
    }
    static bool putBack(const Moves& all) {
        if (std::any_of(all.begin(), all.end(), [](auto& m) { return there(m.first); })) return false;
        bool ok = true;
        for (auto& m : all) ok = ::rename(m.second.c_str(), m.first.c_str()) == 0 && ok;
        return ok;
    }

    // The piece that was open last, or an empty name.
    std::string opened() const {
        std::string name;
        std::ifstream in(folder + "/.open");
        std::getline(in, name);
        return named(name) && there(path(name)) ? name : "";
    }
    void opened(const std::string& name) const { writeWhole(folder + "/.open", name + "\n"); }

    // A name that no piece has yet, such as "slow orbit".
    std::string freshName() const {
        static const char* const FIRST[] = {"slow", "cold", "deep", "far", "low", "dark", "lost", "red", "last", "dead", "long", "silent", "outer", "dusty", "empty", "blue"};
        static const char* const SECOND[] = {"orbit", "cargo", "signal", "deck", "drift", "engine", "moon", "shuttle", "static", "hull", "comet", "airlock", "beacon", "reactor", "relay", "dock"};
        static std::mt19937 chance{std::random_device{}()};
        std::string name;
        for (int i = 0; i < 1000; i++) {
            name = std::string(FIRST[chance() % 16]) + " " + SECOND[chance() % 16];
            if (i > 500) name += " " + std::to_string(i);
            if (!there(path(name)) && !there(takesOf(name))) break;
        }
        return name;
    }

private:
    static time_t changed(const std::string& path) {
        struct stat s{};
        return stat(path.c_str(), &s) == 0 ? s.st_mtime : 0;
    }
public:
    // Of all files that end in .slop, without that.
    static std::vector<std::string> names(const std::string& folder) {
        std::vector<std::string> all;
        DIR* d = opendir(folder.c_str());
        while (const dirent* e = d ? readdir(d) : nullptr) {
            const std::string s = e->d_name;
            if (s.size() > 5 && s.compare(s.size() - 5, 5, ".slop") == 0) all.push_back(s.substr(0, s.size() - 5));
        }
        if (d) closedir(d);
        return all;
    }
};
