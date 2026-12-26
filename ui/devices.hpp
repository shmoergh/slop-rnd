// What is plugged in: the touchscreen, keyboards and MIDI controllers. All of
// them can come and go at any time.

#pragma once

#include "app.hpp"

// ---- settings

inline void App::loadSettings() {
    std::ifstream in(settingsFile());
    for (string l; std::getline(in, l);) {
        const size_t at = l.rfind(' ');
        if (at != string::npos && l[0] != '#') settings[l.substr(0, at)] = l.substr(at + 1);
    }
}

inline void App::saveSettings() {
    const string file = settingsFile(), folder = file.substr(0, file.rfind('/'));
    mkdir(folder.substr(0, folder.rfind('/')).c_str(), 0755);
    mkdir(folder.c_str(), 0755);
    std::ofstream out(file);
    for (auto& s : settings) out << s.first << ' ' << s.second << '\n';
}

inline void App::nextLayout() {
    auto it = layouts().find(settings.count("keyboard") ? settings["keyboard"] : "us");
    if (it == layouts().end() || ++it == layouts().end()) it = layouts().begin();
    settings["keyboard"] = it->first;
    for (Device& d : devices) d.keys.layout = it->first;
    saveSettings();
}

// ---- finding them

inline void App::openDevices() {
    if (touch < 0) openTouch();
    std::set<string> there;
    DIR* dir = opendir("/dev/input");
    while (dirent* e = dir ? readdir(dir) : nullptr) {
        const string path = string("/dev/input/") + e->d_name;
        if (path.compare(0, 16, "/dev/input/event") != 0) continue;
        there.insert(path);
        if (seen.count(path)) continue;
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;                  // tried again in a second, it may not be ready
        seen.insert(path);
        unsigned char has[KEY_MAX / 8 + 1] = {};
        auto key = [&](int k) { return has[k / 8] >> (k % 8) & 1; };
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof has), has) < 0 || !key(KEY_A) || !key(KEY_ENTER) || !key(KEY_SPACE)) { close(fd); continue; }
        ioctl(fd, EVIOCGRAB, 1);               // or it would type into the console as well
        Device d{fd, path, false, {}, {}};
        if (settings.count("keyboard")) d.keys.layout = settings["keyboard"];
        devices.push_back(d);
    }
    if (dir) closedir(dir);
    for (auto it = seen.begin(); it != seen.end();) it = there.count(*it) ? std::next(it) : seen.erase(it);

    dir = opendir("/dev/snd");
    while (dirent* e = dir ? readdir(dir) : nullptr) {
        const string path = string("/dev/snd/") + e->d_name;
        if (path.compare(0, 14, "/dev/snd/midiC") != 0) continue;
        if (std::any_of(devices.begin(), devices.end(), [&](const Device& d) { return d.path == path; })) continue;
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd >= 0) devices.push_back({fd, path, true, {}, {}});
    }
    if (dir) closedir(dir);
}

inline void App::openTouch() {
    DIR* dir = opendir("/sys/class/input");
    while (dirent* e = dir ? readdir(dir) : nullptr) {
        string name = e->d_name;
        if (name.rfind("event", 0) != 0) continue;
        std::ifstream in("/sys/class/input/" + name + "/device/name");
        string device;
        std::getline(in, device);
        if (device.find("ouch") == string::npos) continue;
        touch = open(("/dev/input/" + name).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        input_absinfo info{};
        if (ioctl(touch, EVIOCGABS(ABS_X), &info) == 0 && info.maximum > 0) {
            touchMaxX = info.maximum;
            finger.x = info.value * 800 / (touchMaxX + 1);     // only changes are reported
        }
        if (ioctl(touch, EVIOCGABS(ABS_Y), &info) == 0 && info.maximum > 0) {
            touchMaxY = info.maximum;
            finger.y = info.value * 1280 / (touchMaxY + 1);     // only changes are reported
        }
        break;
    }
    if (dir) closedir(dir);
}

// ---- reading them

inline void App::readDevice(size_t i) {
    Device& d = devices[i];
    ssize_t n;
    if (d.midi) {
        uint8_t bytes[1024];
        std::map<int, double> turned;          // only the newest place counts
        while ((n = read(d.fd, bytes, sizeof bytes)) > 0)
            for (ssize_t k = 0; k < n; k++) if (d.knobs.read(bytes[k])) turned[d.knobs.control] = d.knobs.place;
        const bool gone = n == 0 || (errno != EAGAIN && errno != EINTR);
        if (gone) { close(d.fd); devices.erase(devices.begin() + long(i)); }
        for (auto& t : turned) controlTurned(t.first, t.second);
        return;
    }
    input_event events[64];
    std::vector<KeyPress> all;
    while ((n = read(d.fd, events, sizeof events)) > 0)
        for (size_t k = 0; k < size_t(n) / sizeof(input_event); k++) {
            if (events[k].type == EV_KEY) all.push_back(d.keys.read(events[k].code, events[k].value));
            else if (events[k].type == EV_SYN && events[k].code == SYN_DROPPED) d.keys.forget();
        }
    if (n == 0 || (errno != EAGAIN && errno != EINTR)) {       // pulled out, with keys down perhaps
        close(d.fd);
        seen.erase(d.path);
        devices.erase(devices.begin() + long(i));
        while (!keysDown.empty()) letGo(keysDown.begin()->first);
    }
    for (const KeyPress& k : all) keyPressed(k);
}

// A new knob of a controller becomes the next of ours. To choose, keep a
// finger on a knob or its square on the screen and turn the real one.
inline void App::controlTurned(int control, double place) {
    const string name = "midi " + std::to_string(control);
    const int held = square ? square : heldKnob;
    if (held || !settings.count(name)) {
        int knob = held;
        for (int k = 1; k <= Knobs::COUNT && !knob; k++)
            if (std::none_of(settings.begin(), settings.end(), [&](auto& s) { return s.first.compare(0, 5, "midi ") == 0 && s.second == std::to_string(k); })) knob = k;
        if (!knob) return;
        if (settings[name] != std::to_string(knob)) {
            for (auto it = settings.begin(); it != settings.end();)
                it = it->first.compare(0, 5, "midi ") == 0 && it->second == std::to_string(knob) ? settings.erase(it) : std::next(it);
            settings[name] = std::to_string(knob);
            saveSettings();
        }
    }
    view = KNOBS_VIEW;
    turnKnob(atoi(settings[name].c_str()), place);
}
