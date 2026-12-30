// Running code: blocks, parts, the lights of their notes, and saving.

#pragma once

#include "app.hpp"

// ---- file

inline void App::load() {
    std::ifstream in(file);
    std::vector<Text> read;
    string s;
    while (std::getline(in, s)) read.push_back(decode(s));
    if (read.empty())
        for (const char32_t* t : {U"tempo 120", U"", U"kick: bd*4", U"", U"hats: ~ hh ~ hh", U"  gain .8", U"",
                                  U"tune: arpy*8", U"  notes 0 .. 7", U"  scale c minor", U"  lpf sine 400 to 3000 over 4", U"  room .3"})
            read.push_back(t);
    lines = read;
    leaveScene();
    takePlaces();
}

inline string App::codeText() const {
    string all;
    for (const Text& l : lines) all += encode(l) + "\n";
    return all;
}

inline void App::save() {
    if (trial) return;                        // it is not decided yet
    if (changed && writeWhole(file, codeText())) changed = 0;
    if (noteOpen && !changed) { shelf.opened(piece); noteOpen = false; }
}

// ---- blocks

// A part is a line at the left edge with everything indented under it.
inline bool App::blockAt(int at, Block& b) const {
    if (at < 0 || at >= int(lines.size()) || lines[at].empty()) return false;
    while (at > 0 && (blank(lines[at]) || lines[at][0] == U' ')) at--;
    if (blank(lines[at])) return false;
    b.first = b.last = at;
    for (int i = at + 1; i < int(lines.size()) && (blank(lines[i]) || lines[i][0] == U' '); i++)
        if (!blank(lines[i])) b.last = i;
    return true;
}

inline Text App::blockText(const Block& b) const {
    Text t;
    for (int i = b.first; i <= b.last; i++) t += lines[i] + U"\n";
    return t;
}

// How far the lines right under a part's name are indented.
inline size_t App::indentOf(const Block& b) const {
    for (int i = b.first + 1; i <= b.last; i++) if (!blank(lines[i])) return lines[i].find_first_not_of(U' ');
    return 2;
}

inline Setting App::find(const Block& b, const Knob& knob) const {
    const size_t indent = indentOf(b);
    for (int i = b.first + 1; i <= b.last; i++) {
        const Text l = lines[i].substr(0, Compiler::comment(plain(lines[i])));
        if (blank(l) || l.find_first_not_of(U' ') != indent) continue;
        size_t to = std::min(l.find(U' ', indent), l.size());
        if (std::find(knob.names.begin(), knob.names.end(), l.substr(indent, to - indent)) == knob.names.end()) continue;
        Setting s;
        s.present = true;
        s.line = i;
        size_t value = l.find_first_not_of(U' ', to), end = l.find_last_not_of(U' ') + 1;
        if (value == Text::npos) return s;
        Atom a(plain(l.substr(value, end - value)));
        s.number = a.numeric;
        s.value = a.number;
        s.from = int(value);
        s.to = int(end);
        return s;
    }
    return {};
}

// ---- running code

// Reads a block and plays it. When something is wrong with it, what was
// playing before goes on.
inline void App::evaluate(const Text& t, bool quietly) {
    messages.erase(t);
    if (messages.size() > 200) messages.clear();
    Message m{{}, true};
    findHome();
    try {
        Program p = Compiler::compile(plainLines(t));
        settle();
        if (!p.scale.empty()) {                   // and all that is read with it
            const Text was = known.count("scale") ? known["scale"] : U"";
            known["scale"] = t;
            findHome();
            since = player.bar();
            if (was == t) return;
            const std::map<string, Text> all = known;
            for (auto& k : all) if (playing.count(k.first)) evaluate(k.second, true);
            return;
        }
        if (p.tempo > 0) player.tempo(p.tempo);
        if (p.global.present) player.global(p.global);
        if (p.scene) {
            if (!quietly) startScene(t, p);
            else if (p.scene->name == scene) { player.sceneChanges(changesOf(*p.scene)); known[nameOf(t)] = t; }
            return;
        }
        if (p.key) { say(decode("F" + std::to_string(p.key->number)) + U" is ready"); return; }
        if (p.patch) {
            player.synth(measured(*p.patch));
            synths.insert(p.patch->name);
            known[nameOf(t)] = t;
            since = player.bar();
            for (const Module& s : p.patch->modules)
                if (s.kind->word == "sample" && !soundExists(s.dials[0].choice)) m = noSound(t, s.dials[0].choice);
            if (!m.text.empty()) messages[t] = m;
            return;
        }
        if (p.part.empty()) { known[nameOf(t)] = t; since = player.bar(); return; }
        Block own;                        // synths it plays that were never run
        for (const string& s : p.sounds) if (!synths.count(s) && findSynth(s, own)) evaluate(blockText(own));
        keepSent(t, p.part, ++runs);
        if (quietly) player.change(p.part, p.pattern, runs);
        else {
            if (player.state() == Player::STOPPED) { playing.clear(); away.clear(); scene.clear(); }      // it does the same
            if (playing.emplace(p.part, false).second) away.erase(p.part);
            known[p.part] = t;
            uses[p.part].assign(p.sounds.begin(), p.sounds.end());
            hush();                               // the others first, if it is to be heard alone
            player.play(p.part, p.pattern, runs, false, playing[p.part]);
        }
        known[p.part] = t;
        uses[p.part].assign(p.sounds.begin(), p.sounds.end());
        hush();
        since = player.bar();
        for (const string& s : p.sounds) if (m.text.empty() && !synths.count(s) && !soundExists(s)) m = noSound(t, s);
    } catch (const Mistake& e) {
        m = {decode(e.text), true, e.line, e.column};
    } catch (const TooMuch& e) {
        m.text = decode(e.what());
    }
    if (m.text.empty()) return;
    messages[t] = m;
    Block b;
    if (blockAt(line, b) && blockText(b) == t) follow = true;
}

// Which word it is about, and what was meant if another one is close.
inline Message App::noSound(const Text& block, const string& name) const {
    std::vector<string> all = sampleNames();
    all.insert(all.end(), SYNTHS.begin(), SYNTHS.end());
    all.insert(all.end(), synths.begin(), synths.end());
    Message m{U"no sound called " + decode(name + guess(name, all)), true};
    const Text word = decode(name);
    auto letter = [&](size_t i) { return i < block.size() && (block[i] == U'_' || (block[i] < 128 && isalnum(int(block[i])))); };
    for (size_t at = block.find(word); at != Text::npos; at = block.find(word, at + 1)) {
        if ((at && letter(at - 1)) || letter(at + word.size()) || (at + word.size() < block.size() && !at && block[at + word.size()] == U':')) continue;
        m.line = int(std::count(block.begin(), block.begin() + long(at), U'\n'));
        m.column = int(at - (block.rfind(U'\n', at) + 1));
        break;
    }
    return m;
}

// Notes still to come can be from a slightly older version of the code.
inline void App::keepSent(const Text& code, const string& part, int run) {
    int seen = 0;
    for (auto it = sent.end(); it != sent.begin();)
        if ((--it)->second.part == part && ++seen >= 12) it = sent.erase(it);
    Sent s{part, {}};
    for (size_t at = 0; at < code.size();) {
        size_t end = std::min(code.find(U'\n', at), code.size());
        s.lines.push_back(code.substr(at, end - at));
        at = end + 1;
    }
    sent[run] = s;
}

// Seconds since the kernel started, for the startup log.
inline void App::stampFirstPicture() {
    std::ifstream in("/proc/uptime");
    string uptime;
    in >> uptime;
    std::ofstream("/tmp/slop2-screen") << uptime << '\n';
}

inline void App::checkLoading() {
    if (!exists("/tmp/superdirt-ready")) return;
    loader.done = true;
    loader.expected = now() - loader.begun;
    double uptime = 0;
    std::ifstream("/proc/uptime") >> uptime;
    if (uptime < 60)   // only a power-on is typical, later starts are much faster
        std::ofstream(loadTimesFile()) << loader.expected << '\n';
    begin();
}

inline void App::begin() {
    started = true;
    std::vector<Text> blocks;
    blocks.swap(waiting);
    foldAt = std::max(now() + 0.6, panelSince + 1.2);           // the build-up is seen, however fast the sound was
    if (chime && blocks.empty()) {
        chimeRun = ++runs;
        player.play("chime", Compiler::compile({"chime: bing", "  orbit 10", "  room .25", "  size .8", "  delay .7", "  delaytime .42", "  delayfeedback .7"}).pattern, chimeRun, true);
        foldAt = std::max(foldAt, now() + 2.5);             // moved when the notes are known
    }
    Block b;                              // the tempo and the synths count from the start
    for (int i = 0; i < int(lines.size()); i++)
        if ((lines[i].compare(0, 5, U"tempo") == 0 || lines[i].compare(0, 6, U"synth ") == 0 || lines[i].compare(0, 6, U"global") == 0) && blockAt(i, b) && partOf(blockText(b)).empty())
            evaluate(blockText(b));
    for (const Text& t : blocks) evaluate(t);
    std::ofstream("/tmp/slop2-ready") << "ready\n";
}

inline void App::runBlock(int at) {
    Block b;
    if (!blockAt(at, b)) return;
    takePlaces(b.first, b.last);
    Text t = blockText(b);
    if (!started) {
        if (std::find(waiting.begin(), waiting.end(), t) == waiting.end()) waiting.push_back(t);
        messages[t] = {U"runs when the sound is ready", false};
        return;
    }
    evaluate(t);
}

// The same by hand, which can be seen.
inline void App::launch(int at) {
    Block b;
    const string part = blockAt(at, b) ? partOf(blockText(b)) : "";
    const Text before = known.count(part) ? known[part] : Text();
    runBlock(at);
    if (!part.empty() && blockAt(at, b) && !messages.count(blockText(b))) noticeLead(part, before);
    if (blockAt(at, b) && !messages.count(blockText(b))) beam = {blockText(b), now()};
}

inline void App::toggle(int at) {
    Block b;
    if (!blockAt(at, b)) return;
    auto queued = std::find(waiting.begin(), waiting.end(), blockText(b));
    if (queued != waiting.end()) {
        messages.erase(*queued);
        waiting.erase(queued);
        return;
    }
    string part = partOf(blockText(b));
    auto it = playing.find(part);
    if (part.empty() || it == playing.end() || player.state() == Player::STOPPED) {
        if (!part.empty()) writeWord(part, U"mute", false);
        if (findPart(part, b)) at = b.first;
        runBlock(at);
        return;
    }
    settle();
    since = player.bar();
    const bool on = !quieted(part);
    away.erase(part);                         // it plays, though the scene doesn't have it
    lastEdit = 0;                             // one undo for each
    writeWord(part, U"mute", on);
    hush();
}

// Who is heard, from what the code says and which scene plays.
inline std::set<string> App::effectsOf(const Text& code, const std::vector<string>& sounds, const std::map<string, Text>& known) const {
    std::set<string> all = sharedEffects(code);
    for (const string& s : sounds) {           // and those in the synths that it plays
        auto it = known.find("synth " + s);
        if (it == known.end()) continue;
        for (const string& e : sharedEffects(it->second)) all.insert(e);
    }
    return all;
}

inline void App::tellEffects() {
    std::set<string> wet;
    std::map<string, std::set<string>> has;
    auto look = [&](const std::map<string, Text>& codes, std::map<string, std::vector<string>>& sounds) {
        for (auto& p : codes) {
            if (p.second.empty() || partOf(p.second).empty()) continue;
            has[p.first] = effectsOf(p.second, sounds[p.first], known);
            if (!has[p.first].empty()) wet.insert(p.first);
        }
    };
    if (cueing) look(cueing->known, cueing->uses);
    look(known, uses);
    player.effects(wet);
    const auto groups = player.sharing();
    string now_;
    for (auto& g : groups) now_ += listed(g) + ";";
    if (now_ == sharedNow) return;
    sharedNow = now_;
    if (groups.empty()) return;
    std::set<string> what;
    for (const string& n : groups[0]) for (const string& e : has[n]) what.insert(e);
    say(decode(listed(groups[0]) + " share their " + listed({what.begin(), what.end()}) + (groups.size() > 1 ? ", and more parts do too" : "")));
    hintUntil = now() + 8;
}

inline void App::hush() {
    auto codes = [&](const std::map<string, Text>& more) {
        std::map<string, Text> all;
        for (auto& p : playing) { auto it = known.find(p.first); all[p.first] = it == known.end() ? Text() : it->second; }
        for (auto& p : more) all.emplace(p.first, p.second);
        return all;
    };
    for (auto& p : silenced(codes({}), away)) {
        const bool silent = p.second && !(trial && trial->parts.count(p.first));       // what is tried is heard
        player.mute(p.first, playing[p.first] = silent);
    }
    tellEffects();
    if (!cueing) return;
    std::map<string, Text> coming;
    for (const string& part : cueing->parts) { auto it = cueing->known.find(part); if (it != cueing->known.end()) coming[part] = it->second; }
    const std::map<string, Text> all = codes(coming);
    std::set<string> out;
    for (auto& p : all) if (std::find(cueing->parts.begin(), cueing->parts.end(), p.first) == cueing->parts.end()) out.insert(p.first);
    player.muteCued(silenced(all, out));
}

// In the code as it stands, and in the code that plays, which may be an older one.
inline void App::writeWord(const string& part, const Text& word, bool on) {
    Block b;
    if (findPart(part, b)) {
        const Text before = blockText(b);
        if (saysWord(before, word) != on) {
            if (!trial) remember('m');
            const int top = scroll < int(layout.size()) ? layout[size_t(scroll)].line : 0, at = setWord(lines, b.first, word, on);
            if (at <= top && top) scroll = std::max(0, scroll + (on ? 1 : -1));      // what is on the screen stays there
            if (line >= at) line = std::max(line + (on ? 1 : -1), 0);
            col = std::min(col, int(lines[size_t(line)].size()));
            anchor.line = -1;
            changed = now();
            findPart(part, b);
            auto m = messages.find(before);
            if (m != messages.end()) { const Message old = m->second; messages.erase(m); messages[blockText(b)] = old; }
        }
    }
    if (trial) {                              // it stays when what is tried goes
        for (int i = 0; i < int(trial->lines.size()); i++)
            if (!trial->lines[size_t(i)].empty() && trial->lines[size_t(i)][0] != U' ' && partOf(trial->lines[size_t(i)]) == part) { setWord(trial->lines, i, word, on); break; }
        auto t = trial->known.find(part);
        if (t != trial->known.end()) t->second = withWord(t->second, word, on);
    }
    auto it = known.find(part);
    if (it != known.end() && saysWord(it->second, word) != on) evaluate(withWord(it->second, word, on), true);
}

// After undo: what was said about who is heard counts at once.
inline void App::obeyWords() {
    const std::map<string, bool> all = playing;
    for (auto& p : all) {
        Block b;
        auto it = known.find(p.first);
        if (it == known.end() || !findPart(p.first, b)) continue;
        Text t = it->second;
        for (const char32_t* word : {U"mute", U"solo"}) t = withWord(t, word, saysWord(blockText(b), word));
        auto bare = [](const Text& code) { return withWord(withWord(code, U"mute", false), U"solo", false); };
        if (t != it->second) evaluate(bare(t) == bare(blockText(b)) ? blockText(b) : t, true);
    }
}

inline void App::stopAll() {
    settle();
    dirtyKnob = false;
    for (const Text& t : waiting) messages.erase(t);
    waiting.clear();
    player.stop();
    if (cueing) enterScene();                 // it is what plays next
    lights.clear();
    hits.clear();
    since = 0;
}

// Pauses, goes on, or plays the whole piece when nothing was run yet.
inline void App::playPause() {
    if (!started) { say(U"the sound is still starting"); return; }
    const Player::State state = playing.empty() ? Player::SILENT : player.state();
    if (state == Player::PLAYING) {
        player.pause();
        lights.clear();
        hits.clear();
    } else if (state != Player::SILENT) player.start();
    else {
        takePlaces();
        std::vector<Text> all;
        Block b;
        for (int i = 0; i < int(lines.size()); i++)
            if (blockAt(i, b) && b.first == i && nameOf(lines[i]).compare(0, 4, "key ") != 0 && sceneOf(lines[i]).empty()) all.push_back(blockText(b));
        for (const Text& t : all) if (partOf(t).empty()) evaluate(t);
        const auto scenes = sceneList();
        if (!scenes.empty()) goScene(scenes[0].second);        // with scenes, a piece starts with the first
        else {
            std::stable_partition(all.begin(), all.end(), [](const Text& t) { return saysWord(t, U"solo"); });      // or the others would be heard for a moment
            for (const Text& t : all) if (!partOf(t).empty()) evaluate(t);
        }
        if (playing.empty() && scenes.empty()) say(U"there is no part to play yet");
    }
}

// ---- back to safety

// "kick", "synth hauler", "scene drop", "key 3" or "tempo"
inline string App::nameOf(const Text& block) {
    const string part = partOf(block);
    if (!part.empty()) return part;
    std::istringstream in(plain(block.substr(0, block.find(U'\n'))));
    string word, second;
    in >> word >> second;
    if (word == "scene") second = sceneOf(block.substr(0, block.find(U'\n')));
    return word == "tempo" || word == "scale" || word == "global" ? word : word + " " + second;
}

// Call before a change, and now and then: remembers what has played long enough.
inline void App::settle() {
    if (playing.empty() || player.state() != Player::PLAYING || player.bar() - since < 8) return;
    safe = {known, playing, away, player.tempo(), scene};
    for (auto it = safe.code.begin(); it != safe.code.end();)          // only what sounds, and what it needs
        it = it->first == "tempo" || it->first == "scale" || it->first == "global" || it->first.compare(0, 6, "synth ") == 0 || it->first == "scene " + scene || playing.count(it->first) ? std::next(it) : safe.code.erase(it);
}

inline void App::replaceBlock(const Block& b, const Text& t) {
    std::vector<Text> code;
    for (size_t at = 0; at < t.size(); at = t.find(U'\n', at) + 1) code.push_back(t.substr(at, t.find(U'\n', at) - at));
    lines.erase(lines.begin() + b.first, lines.begin() + b.last + 1);
    lines.insert(lines.begin() + b.first, code.begin(), code.end());
    if (line > b.last) line += int(code.size()) - (b.last - b.first + 1);
    else if (line > b.first) line = std::min(line, b.first + int(code.size()) - 1);
    col = std::clamp(col, 0, int(lines[line].size()));
}

inline void App::backToSafety() {
    if (trial) dropTrial();
    settle();
    if (safe.playing.empty()) { say(U"nothing has played for 8 bars yet"); return; }
    const Version back = safe;
    remember('x');
    dirtyKnob = false;
    while (!keysDown.empty()) letGo(keysDown.begin()->first);
    cameBack.clear();
    player.uncue();
    cueing.reset();
    for (auto& code : back.code) {
        bool found = false;
        Block b;
        for (int i = 0; i < int(lines.size()) && !found; i++) {
            if (blank(lines[i]) || lines[i][0] == U' ' || nameOf(lines[i]) != code.first || !blockAt(i, b)) continue;
            found = true;
            if (blockText(b) != code.second) replaceBlock(b, code.second);
        }
        if (found) continue;
        if (!blank(lines.back())) lines.push_back(U"");
        const int at = int(lines.size());
        lines.push_back(U"");
        replaceBlock({at, at}, code.second);
    }
    anchor.line = -1;
    takePlaces();
    for (auto it = playing.begin(); it != playing.end();)
        if (back.playing.count(it->first)) ++it;
        else { player.drop(it->first); it = playing.erase(it); }
    player.tempo(back.tempo);
    std::vector<Text> all;                     // as they are now, with their knobs in place
    Block b;
    for (int i = 0; i < int(lines.size()); i++)
        if (blockAt(i, b) && b.first == i && back.code.count(nameOf(lines[i]))) all.push_back(blockText(b));
    std::map<string, Change> changes;
    scene = back.scene;
    away = back.away;
    for (const Text& t : all) {
        if (!partOf(t).empty()) continue;
        if (sceneOf(t.substr(0, t.find(U'\n'))).empty()) { evaluate(t); continue; }
        try { changes = changesOf(*Compiler::compile(plainLines(t)).scene); known[nameOf(t)] = t; } catch (const Mistake&) {}
    }
    player.sceneChanges(changes);
    for (const Text& t : all) if (!partOf(t).empty()) evaluate(t);
    for (auto& p : back.playing) playing.emplace(p.first, p.second);
    away = back.away;
    hush();
    since = player.bar();
    if (page == SOUND_PAGE || page == LIBRARY_PAGE) { page = CODE_PAGE; screen.uncover(); }
    say(U"back to what played before");
}

// ---- lights

inline void App::hearLights() {
    for (const Light& light : player.lights()) {
        if (light.run == chimeRun && panel) foldAt = std::max(light.start + 0.4, panelSince + 1.2);
        if (lights.size() < 2000) lights.push_back(light);
        if (page == SOUND_PAGE && !draft.part.empty() && light.part == draft.part && hits.size() < 1000)
            hits.push_back({patch.name, light.start, light.end - light.start, 0, player.tempo() / 240, light.keys});
    }
    for (const Hit& h : player.hits()) if ((h.synth == patch.name || (h.synth == "preview0" && !draft.part.empty())) && hits.size() < 1000) hits.push_back(h);
    for (auto& bad : player.troubles()) {
        playing.erase(bad.first);
        hush();
        since = player.bar();
        Block b;
        for (int i = 0; i < int(lines.size()); i++)
            if (blockAt(i, b) && b.first == i && partOf(lines[i]) == bad.first) messages[blockText(b)] = {decode(bad.second), true};
    }
    double t = now();
    lights.erase(std::remove_if(lights.begin(), lights.end(), [&](const Light& l) { return l.end < t - 0.1; }), lights.end());
    hits.erase(std::remove_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.start + h.length < t - 2; }), hits.end());
}

// When the picture next has to change.
inline double App::nextLight() const {
    double next = 1e18;
    for (const Light& l : lights)
        for (double t : {l.start, flashEnd(l), l.end})
            if (t > drawn) next = std::min(next, t);
    if (!playing.empty() && player.state() == Player::PLAYING) {        // the light in the top bar
        const auto [since, length] = beat();
        next = std::min(next, now() + (since < BEAT ? BEAT : length) - since);
    }
    if (page == SOUND_PAGE) for (const Hit& h : hits) if (h.start > drawn) next = std::min(next, h.start);
    if (page == LIBRARY_PAGE && !playing.empty() && player.state() == Player::PLAYING) {      // the next step
        const double at = player.bar() * 16;
        next = std::min(next, now() + (std::floor(at) + 1 - at) / 16 * 240 / player.tempo() + .002);
    }
    if (loading) next = std::min(next, player.due());
    if (cueing) next = std::min(next, player.cueDue());
    return next;
}

// Finds a playing note in the code as it is now, which may have been edited
// since it was run. Without a match there is no light.
inline bool App::locate(const Light& l, int& at, int& shift) const {
    auto it = sent.find(l.run);
    if (it == sent.end() || l.line >= int(it->second.lines.size())) return false;
    const Text& old = it->second.lines[l.line];
    if (l.to > int(old.size()) || l.from >= l.to) return false;
    Block b;
    for (int first = 0; first < int(lines.size()); first = b.last + 1) {
        if (!blockAt(first, b) || b.last < first) { b.last = first; continue; }
        if (partOf(lines[first]) != it->second.part) continue;
        if (first + l.line <= b.last) {
            at = first + l.line;
            const Text& line = lines[at];
            shift = 0;
            if (line.compare(0, l.to, old, 0, l.to) == 0) return true;
            size_t rest = old.size() - l.from;                      // changed further left
            shift = int(line.size()) - int(old.size());
            if (line.size() >= rest && line.compare(line.size() - rest, rest, old, l.from, rest) == 0) return true;
        }
        shift = 0;
        for (at = first; at <= b.last; at++) if (lines[at] == old) return true;
    }
    return false;
}

// ---- once a second

inline void App::everySecond() {
    if (noteOpen || (changed && now() - changed > 1)) save();
    settle();
    openDevices();
    if (page == FILES_PAGE && !errand.valid()) stick = findStick();
    if (errand.valid() && errand.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        say(decode(errand.get()));
        hintUntil = now() + 8;                 // it is the last word on whether the stick can go
        if (page == FILES_PAGE) listPieces();
        listKept();
    }
    // Without a "global" in the code there is none, however it went
    if (known.count("global") && std::none_of(lines.begin(), lines.end(), [](const Text& l) { return nameOf(l) == "global"; })) {
        known.erase("global");
        player.global({});
    }
    if (started) tellEffects();
    if (started) player.turned();             // in case the sound engine has started again
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(57110);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(scsynth, "/status\0,\0\0\0", 12, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
}

// "/status.reply" ,iiiiiffdd: the first float is the average CPU load.
inline void App::audioStatus() {
    uint8_t p[4096];
    ssize_t n;
    while ((n = recv(scsynth, p, sizeof p, 0)) > 0) {
        if (hearMeters(p, size_t(n))) continue;
        if (n < 52 || memcmp(p, "/status.reply", 13) != 0) continue;
        size_t at = 16;
        at += (strnlen(reinterpret_cast<char*>(p) + at, 32) + 4) & ~size_t(3);
        at += 5 * 4;
        if (at + 4 > size_t(n)) continue;
        uint32_t raw;
        memcpy(&raw, p + at, 4);
        raw = ntohl(raw);
        float load;
        memcpy(&load, &raw, 4);
        cpu = load;
        cpuTime = now();
        const int64_t part = int64_t(cpuTime * MINUTE / 60);         // the most in each part of the minute
        for (; loadAt < part; loadAt = std::max(loadAt + 1, part - MINUTE)) {
            std::rotate(loads.begin(), loads.begin() + 1, loads.end());
            loads.back() = 0;
        }
        loads.back() = std::max(loads.back(), load);
        uint64_t bits = 0;                                  // the first double: the sample rate
        for (size_t i = at + 8; i < at + 16 && i < size_t(n); i++) bits = bits << 8 | p[i];
        double rate;
        memcpy(&rate, &bits, 8);
        if (rate > 1000 && rate < 1e6) audioRate = int(rate);
    }
}
