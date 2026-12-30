// What every word of the language means, with examples that work as they are,
// and what fits at a place in the code. The list while typing and the view
// "help" under the code are made of it.

#pragma once

#include "language.hpp"
#include "patch.hpp"

#include <cstring>
#include <string>
#include <vector>

struct Help {
    enum Group { STEPS, NOTES, EFFECTS, CHANGES, CHANCE, PIECE, SYNTH, DETAIL };
    Group group;
    std::string word, also;                    // also: other words for it, to be found by
    std::string says;
    std::vector<std::string> examples;         // whole lines, the way they stand in the code
};

inline const std::vector<Help>& helps() {
    using H = Help;
    static const std::vector<Help> all = {
        // ---- inside a rhythm: the word is what to look for in the code
        {H::STEPS, "a b", "sequence after", "Steps share the bar equally: two get half of it each, four a quarter.", {"bd cp", "bd hh cp hh"}},
        {H::STEPS, "~", "silence rest pause", "Silence for one step. A - alone does the same.", {"bd ~ cp ~", "~ hh ~ hh"}},
        {H::STEPS, "[ ]", "group together chord both comma pick", "Several steps in the time of one. With a comma they play at once, with | one of them is picked each bar.", {"bd [hh hh]", "[bd, hh*8]", "[bd | cp | sn]"}},
        {H::STEPS, "< >", "alternate turns", "One of them each bar, taking turns.", {"<bd cp>", "bd <cp sn hh>"}},
        {H::STEPS, "*", "times faster repeat", "That many times in the same time.", {"bd*4", "[bd cp]*2", "hh*<8 16>"}},
        {H::STEPS, "/", "slower", "Spread over that many bars.", {"[bd cp]/2", "[0 3 5 7]/2"}},
        {H::STEPS, "!", "again copy", "The step again, each time as long as the others.", {"bd!3 cp"}},
        {H::STEPS, "@", "longer weight", "That much longer than the other steps. A _ after a step makes it one longer.", {"bd@3 cp", "0 _ _ 3"}},
        {H::STEPS, "?", "maybe random chance", "Sometimes left out: half the time, or as often as the number says.", {"hh*8?", "hh*8?.2"}},
        {H::STEPS, "( )", "euclid spread", "Hits spread over steps as evenly as possible. A third number is where to start.", {"bd(3,8)", "bd(3,8,2)", "cp(<3 5>,8)"}},
        {H::STEPS, ":", "number variation", "Another sample of the same sound, by its number.", {"hh:2", "bd:<0 1 2 3>"}},
        {H::STEPS, "..", "count range", "Counts from one number to the other, one step each.", {"0 .. 7"}},
        {H::STEPS, "{ }", "polymeter steps", "Its steps go round at the pace after %, however many there are.", {"{0 3 5}%8", "{bd cp hh}%4"}},

        // ---- what plays
        {H::NOTES, "sound", "s sample drum synth instrument", "What plays: a folder of samples, a synth, or a sound of your own. Several names make a rhythm.", {"sound bd cp", "sound supersaw", "sound hh*8"}},
        {H::NOTES, "notes", "note melody pitch key", "Which notes. Numbers count steps of the scale, or keys if there is none. Names work too: middle C is c4.", {"notes 0 2 4 7", "notes 0 ~ [3 5] <7 9>", "notes c4 eb4 g4"}},
        {H::NOTES, "scale", "key mode tonality", "The root and the scale that the numbers in notes count in. On a line of its own at the left edge it is for the whole piece.", {"scale a1 minor", "scale c4 majorpentatonic", "scale <a1 f1> minor"}},
        {H::NOTES, "root", "base", "Which note 0 is, without choosing a scale.", {"root a1", "root <a1 c2>"}},
        {H::NOTES, "chords", "chord harmony", "Chords by name. Together with notes, the numbers pick single notes of the chord.", {"chords am7 fmaj7", "chords <am7 dm7 g7 c>", "chords am ~ f ~"}},
        {H::NOTES, "rhythm", "struct pattern when", "When to play. x is a hit. Everything else takes its values from there.", {"rhythm x ~ x x", "rhythm x(3,8)", "rhythm x*16"}},
        {H::NOTES, "euclid", "spread", "That many hits spread over that many steps.", {"euclid 3 8", "euclid 5 16"}},
        {H::NOTES, "n", "number variation", "Which sample of a folder, counted from 0.", {"n 0 3 5", "n <0 1 2 3>"}},
        {H::NOTES, "octave", "higher lower", "Up or down by whole octaves.", {"octave 1", "octave <0 1>", "octave -1"}},
        {H::NOTES, "transpose", "higher lower shift", "Up or down by keys of the piano, whatever the scale.", {"transpose 7", "transpose <0 5>"}},
        {H::NOTES, "add", "higher shift", "Up by steps of the scale. A pattern makes a melody out of a riff.", {"add 2", "add <0 2 4>"}},

        // ---- how it sounds
        {H::EFFECTS, "gain", "volume vol loud level quiet", "How loud. 1 is as the sound was made. .9 is 4 dB quieter, .7 is 12 and .5 is 24.", {"gain .8", "gain [1 .7 .9 .7]*4", "gain * .8"}},
        {H::EFFECTS, "pan", "left right stereo", "Where from: 0 is left, .5 the middle, 1 right.", {"pan .3", "pan 0 1", "pan sine 0 to 1 over 4"}},
        {H::EFFECTS, "lpf", "cutoff filter lowpass dark muffled", "Takes away what is above this frequency. Low numbers sound dark.", {"lpf 800", "lpf sine 200 to 4000 over 8", "lpf knob 1 200 to 4000"}},
        {H::EFFECTS, "res", "resonance lpq filter squelch acid", "Makes the lpf whistle at its edge, from 0 to about .5.", {"res .3", "res <.1 .4>"}},
        {H::EFFECTS, "hpf", "hcutoff filter highpass thin", "Takes away what is below this frequency. Good for making room for the bass.", {"hpf 300", "hpf saw 100 to 4000 over 4"}},
        {H::EFFECTS, "hpq", "hresonance", "Makes the hpf whistle at its edge.", {"hpq .3"}},
        {H::EFFECTS, "bpf", "bandf filter bandpass telephone", "Leaves only what is around this frequency.", {"bpf 1000", "bpf sine 400 to 3000 over 4"}},
        {H::EFFECTS, "bpq", "bandq", "How narrow the bpf is.", {"bpq 4"}},
        {H::EFFECTS, "room", "reverb hall space echo", "How much reverb, from 0 to 1.", {"room .4", "room 0 .8"}},
        {H::EFFECTS, "size", "roomsize reverb", "How big the room is, from 0 to 1.", {"size .8"}},
        {H::EFFECTS, "dry", "reverb", "How much of the plain sound stays next to the reverb.", {"dry .5"}},
        {H::EFFECTS, "delay", "echo repeat", "How much of it comes back as echoes, from 0 to .9.", {"delay .4", "delay <0 0 0 .7>"}},
        {H::EFFECTS, "delaytime", "echo", "The time between two echoes, in seconds.", {"delaytime .25"}},
        {H::EFFECTS, "delayfeedback", "feedback echo", "How long the echoes go on, below 1.", {"delayfeedback .6"}},
        {H::EFFECTS, "speed", "pitch tempo backwards reverse", "How fast a sample plays, which moves its pitch too. Below 0 it runs backwards.", {"speed 1.5", "speed 1 -1", "speed <1 .5>"}},
        {H::EFFECTS, "accelerate", "slide bend glide", "Bends the pitch while a note plays.", {"accelerate 1", "accelerate -2"}},
        {H::EFFECTS, "length", "sustain duration long short", "How long every note is, in seconds.", {"length .2"}},
        {H::EFFECTS, "legato", "clip short long staccato", "How long a note is, next to its step: 1 fills it, .5 is half of it.", {"legato .5", "legato 1"}},
        {H::EFFECTS, "attack", "fade envelope soft", "How many seconds a note takes to come up.", {"attack .1"}},
        {H::EFFECTS, "hold", "envelope", "How many seconds a note stays up between attack and release.", {"hold .2"}},
        {H::EFFECTS, "decay", "envelope", "How many seconds a note takes to fall after its start.", {"decay .2"}},
        {H::EFFECTS, "release", "fade envelope tail", "How many seconds a note takes to die away.", {"release .5"}},
        {H::EFFECTS, "compress", "compressor punch even loud", "Evens out how loud a part is, from 0 to 1. attack and release can go under it.", {"compress .4"}},
        {H::EFFECTS, "mute", "silent quiet off", "The part is silent, and goes on counting. M in the mixer writes this and takes it away.", {"mute"}},
        {H::EFFECTS, "solo", "alone only", "Only this part is heard. S in the mixer writes this and takes it away.", {"solo"}},
        {H::EFFECTS, "sidechain", "duck pump dip", "How far the part goes down at every note of the one that has sidechain control.", {"sidechain .5", "sidechain control"}},
        {H::EFFECTS, "shape", "drive distortion overdrive warm", "Drives the sound, from warm to harsh. Stay below 1.", {"shape .4"}},
        {H::EFFECTS, "distort", "dist distortion fuzz", "A harsh distortion.", {"distort .3"}},
        {H::EFFECTS, "crush", "bitcrush lofi", "Fewer bits: 16 is clean, 4 is rough.", {"crush 6", "crush <16 6 4>"}},
        {H::EFFECTS, "coarse", "lofi bitcrush", "A lower sample rate. The higher, the rougher.", {"coarse 8"}},
        {H::EFFECTS, "squiz", "raise bubbly", "Pushes the pitch up in a bubbly way. Try 2 and more.", {"squiz 2"}},
        {H::EFFECTS, "vowel", "voice talk formant", "Makes it speak: a, e, i, o or u.", {"vowel a e i o", "vowel <a o>"}},
        {H::EFFECTS, "begin", "start sample cut", "Where in the sample to start, from 0 to 1.", {"begin .25", "begin <0 .25 .5>"}},
        {H::EFFECTS, "end", "sample cut", "Where in the sample to stop, from 0 to 1.", {"end .5"}},
        {H::EFFECTS, "cut", "choke stop hats", "Notes with the same number stop each other, like an open and a closed hat.", {"cut 1"}},
        {H::EFFECTS, "unit", "speed", "What speed counts in: r is a ratio, c is bars.", {"unit c"}},
        {H::EFFECTS, "loop", "sample again", "How many times the sample goes round.", {"loop 2"}},
        {H::EFFECTS, "djf", "filter dj", "One filter for both ways: below .5 it gets dark, above it gets thin.", {"djf .3", "djf <.3 .5 .7>"}},
        {H::EFFECTS, "phaserrate", "phaser", "How fast the phaser goes round. It needs phaserdepth.", {"phaserrate 2"}},
        {H::EFFECTS, "phaserdepth", "phaser", "How deep the phaser is, from 0 to 1.", {"phaserdepth .5"}},
        {H::EFFECTS, "tremolorate", "tremolo wobble", "How fast the loudness wobbles. It needs tremolodepth.", {"tremolorate 4"}},
        {H::EFFECTS, "tremolodepth", "tremolo wobble", "How deep that wobble is, from 0 to 1.", {"tremolodepth .7"}},
        {H::EFFECTS, "leslie", "organ rotary", "A turning loudspeaker, from 0 to 1.", {"leslie .5"}},
        {H::EFFECTS, "lrate", "leslie", "How fast the leslie turns.", {"lrate 6"}},
        {H::EFFECTS, "lsize", "leslie", "How big the leslie is.", {"lsize .3"}},
        {H::EFFECTS, "triode", "tube distortion", "A distortion like a tube.", {"triode .5"}},
        {H::EFFECTS, "krush", "distortion", "A distortion with its own filter, kcutoff.", {"krush 2"}},
        {H::EFFECTS, "kcutoff", "krush", "The filter of krush.", {"kcutoff 2000"}},
        {H::EFFECTS, "octer", "octave", "Adds the octave above.", {"octer .5"}},
        {H::EFFECTS, "octersub", "octave", "Adds the octave below.", {"octersub .5"}},
        {H::EFFECTS, "octersubsub", "octave", "Adds two octaves below.", {"octersubsub .5"}},
        {H::EFFECTS, "ring", "ringmod metallic robot", "Ring modulation: metallic. Its frequency is ringf.", {"ring .5"}},
        {H::EFFECTS, "ringf", "ring", "The frequency of ring.", {"ringf 300"}},
        {H::EFFECTS, "ringdf", "ring", "How far the frequency of ring slides.", {"ringdf 100"}},
        {H::EFFECTS, "freeze", "spectral hold", "1 holds the sound still.", {"freeze 1"}},
        {H::EFFECTS, "comb", "spectral", "Leaves teeth like a comb in the frequencies.", {"comb .3"}},
        {H::EFFECTS, "smear", "spectral blur", "Blurs the frequencies into each other.", {"smear .5"}},
        {H::EFFECTS, "scram", "spectral", "Mixes the frequencies up.", {"scram .3"}},
        {H::EFFECTS, "binshift", "spectral", "Moves the frequencies.", {"binshift .3"}},
        {H::EFFECTS, "hbrick", "spectral highpass", "A steep cut from below, from 0 to 1.", {"hbrick .2"}},
        {H::EFFECTS, "lbrick", "spectral lowpass", "A steep cut from above, from 0 to 1.", {"lbrick .3"}},
        {H::EFFECTS, "waveloss", "lofi broken", "Drops pieces of the wave, up to 100.", {"waveloss 40"}},
        {H::EFFECTS, "enhance", "spectral bright", "Brings out the strongest frequencies.", {"enhance .5"}},
        {H::EFFECTS, "partials", "spectral", "Keeps only that many of the strongest frequencies.", {"partials 8"}},
        {H::EFFECTS, "fshift", "frequency shift", "Moves all frequencies by that many Hz.", {"fshift 100"}},
        {H::EFFECTS, "fshiftnote", "frequency shift", "Makes fshift follow the note.", {"fshiftnote 1"}},
        {H::EFFECTS, "fshiftphase", "frequency shift", "The phase of fshift.", {"fshiftphase .5"}},
        {H::EFFECTS, "voice", "synth", "Another variant of the synth. What it does depends on the synth.", {"voice .5"}},
        {H::EFFECTS, "detune", "synth wide", "How far the voices of a synth are out of tune with each other.", {"detune .2"}},
        {H::EFFECTS, "slide", "synth glide", "Lets the pitch of some synths slide.", {"slide .2"}},
        {H::EFFECTS, "semitone", "synth interval", "The second voice of supersaw and its relatives, in keys.", {"semitone 7"}},
        {H::EFFECTS, "lfo", "synth wobble", "How strong the built-in wobble of a synth is.", {"lfo 1"}},
        {H::EFFECTS, "rate", "synth wobble", "How fast that wobble is.", {"rate 2"}},
        {H::EFFECTS, "pitch1", "synth", "A setting of its own for some synths.", {"pitch1 2"}},
        {H::EFFECTS, "pitch2", "synth", "A setting of its own for some synths.", {"pitch2 2"}},
        {H::EFFECTS, "pitch3", "synth", "A setting of its own for some synths.", {"pitch3 2"}},
        {H::EFFECTS, "velocity", "piano touch", "How hard a key is struck, for superpiano and a few others.", {"velocity .5"}},
        {H::EFFECTS, "expression", "loud", "Another volume, used by few sounds.", {"expression .8"}},
        {H::EFFECTS, "overgain", "loud", "Is added to gain.", {"overgain .1"}},
        {H::EFFECTS, "overshape", "drive", "Is added to shape.", {"overshape .1"}},
        {H::EFFECTS, "nudge", "late timing shift", "Moves notes by seconds, for a feel that is not on the grid.", {"nudge .02"}},
        {H::EFFECTS, "lock", "delay", "1 makes delaytime count in bars instead of seconds.", {"lock 1"}},
        {H::EFFECTS, "orbit", "bus", "Which set of effects the part goes through.", {"orbit 3"}},
        {H::EFFECTS, "channel", "output", "Which output it goes to.", {"channel 0"}},

        // ---- what happens to the pattern
        {H::CHANGES, "fast", "speed double", "The whole pattern that many times faster.", {"fast 2", "fast <1 2>"}},
        {H::CHANGES, "slow", "speed half", "The whole pattern spread over that many bars.", {"slow 2"}},
        {H::CHANGES, "hurry", "fast double speed", "Faster, and samples get higher with it.", {"hurry 2", "hurry <1 1 1 2>"}},
        {H::CHANGES, "early", "shift before", "Earlier by a part of a bar.", {"early .25"}},
        {H::CHANGES, "late", "shift after", "Later by a part of a bar.", {"late .125"}},
        {H::CHANGES, "reverse", "rev backwards", "Every bar from its end to its start.", {"reverse"}},
        {H::CHANGES, "palindrome", "backwards", "Forwards one bar, backwards the next.", {"palindrome"}},
        {H::CHANGES, "swing", "groove shuffle feel", "Delays every second one. 8 means pairs of 16ths; a second number is how much.", {"swing 8", "swing 8 .3"}},
        {H::CHANGES, "repeat", "ply stutter double roll", "Every note that many times, in its own time.", {"repeat 2", "repeat <1 1 2 3>"}},
        {H::CHANGES, "iter", "rotate turn", "Starts one piece later every bar.", {"iter 4"}},
        {H::CHANGES, "shuffle", "random order", "Cuts the bar into pieces and mixes them, each one once.", {"shuffle 4"}},
        {H::CHANGES, "scramble", "random order", "Cuts the bar into pieces and picks any of them, again and again.", {"scramble 4"}},
        {H::CHANGES, "linger", "loop short", "Repeats only the first part of the bar.", {"linger .25"}},
        {H::CHANGES, "echo", "stut repeat delay", "Copies that get quieter: how many, how far apart in bars, how much is left each time.", {"echo 3 .125 .6"}},
        {H::CHANGES, "drop", "degrade random fewer", "Leaves out some notes by chance.", {"drop .3"}},
        {H::CHANGES, "mask", "mute hide bars", "Plays where the pattern is 1 and is silent where it is 0.", {"mask <1 1 1 0>", "mask 1 0 1 1"}},
        {H::CHANGES, "chop", "granular cut slice", "Cuts every sample into that many pieces, played one after the other.", {"chop 4"}},
        {H::CHANGES, "striate", "granular cut slice", "Cuts samples into pieces and weaves them together.", {"striate 4"}},
        {H::CHANGES, "slice", "break cut chop loop", "Cuts a sample into pieces and plays them in your order.", {"slice 8 0 3 2 1", "slice 8 0 .. 7"}},
        {H::CHANGES, "loopat", "break loop fit tempo", "Fits a loop into that many bars.", {"loopat 2"}},
        {H::CHANGES, "steps", "values", "Reads something that moves in that many steps a bar.", {"steps 8"}},

        // ---- only now and then
        {H::CHANCE, "every", "sometimes fill last bar", "Does what follows in the last of every so many bars.", {"every 4: fast 2", "every 8: reverse"}},
        {H::CHANCE, "sometimes", "random maybe half", "Does it to half of the notes.", {"sometimes: speed 2"}},
        {H::CHANCE, "often", "random maybe", "Does it to three quarters of the notes.", {"often: room .5"}},
        {H::CHANCE, "rarely", "random maybe", "Does it to a quarter of the notes.", {"rarely: speed -1"}},
        {H::CHANCE, "chance", "random maybe probability", "Does it to as many notes as you say, from 0 to 1.", {"chance .1: repeat 3"}},
        {H::CHANCE, "bars", "random maybe", "Does it in some of the bars, from 0 to 1.", {"bars .3: hurry 2"}},
        {H::CHANCE, "when", "bars pattern", "Does it where the pattern is not 0.", {"when <0 0 1>: fast 2"}},
        {H::CHANCE, "chunk", "part moving", "Does it to one piece of the bar, the next one each time.", {"chunk 4: hurry 2"}},
        {H::CHANCE, "off", "copy canon delay layer", "Adds a copy that much later, with something changed.", {"off .125: add 2", "off .25: gain .7"}},
        {H::CHANCE, "layer", "copy superimpose together", "Adds a copy at the same time, with something changed.", {"layer: octave 1"}},
        {H::CHANCE, "right", "stereo jux wide", "The plain part on the left, the changed one on the right.", {"right: reverse", "right: fast 2"}},
        {H::CHANCE, "inside", "half", "Does it as if the bar were that many times shorter.", {"inside 2: reverse"}},

        // ---- at the left edge
        {H::PIECE, "part", "name track instrument", "A part has a name and lines under it. kick: bd*4 is short for a part with one sound line.", {"kick: bd*4", "bass\n  notes 0 ~ 0 3\n  scale a1 minor\n  sound supersaw"}},
        {H::PIECE, "tempo", "bpm speed", "Beats per minute, four to a bar.", {"tempo 124"}},
        {H::PIECE, "scale", "key mode", "The scale of the whole piece. Every part without one of its own reads its numbers in it.", {"scale a minor"}},
        {H::PIECE, "synth", "sound own instrument patch module", "A sound of your own, made of modules. A part plays it by its name.", {"synth hauler\n  saw .8\n  lpf 600 follow env .4\n    res .3\n  env\n    decay .3\n  out .8"}},
        {H::PIECE, "scene", "arrangement section song", "Which parts play together. It stands in the strip above the code.", {"scene drop\n  kick hats\n  bass"}},
        {H::PIECE, "global", "master compressor eq mix", "Everything together: compress, and low, mid and high in dB.", {"global\n  compress .4\n  low 2"}},
        {H::PIECE, "key", "hotkey f2 function", "A job for one of the keys F2 to F12.", {"key 2 mute kick", "key 3 solo bass", "key 4 tap tempo", "key 5 hold\n  hurry 2"}},

        // ---- the modules of a sound
        {H::SYNTH, "saw", "oscillator source", "A bright, buzzing wave. The number is how loud it is.", {"saw .8"}},
        {H::SYNTH, "pulse", "square oscillator source", "A hollow wave, with a width.", {"pulse .8"}},
        {H::SYNTH, "tri", "triangle oscillator source", "A soft wave.", {"tri .8"}},
        {H::SYNTH, "sine", "oscillator source sub", "The plainest wave. Good for a deep bass.", {"sine .8"}},
        {H::SYNTH, "super", "supersaw wide source", "Many saws a little out of tune. spread is how far.", {"super .7"}},
        {H::SYNTH, "fm", "bell source metallic", "Two waves that bend each other: bells and metal. ratio and depth go under it.", {"fm .7"}},
        {H::SYNTH, "noise", "hiss wind source", "Noise. colour makes it darker.", {"noise .2"}},
        {H::SYNTH, "sample", "recording source", "Plays a folder of samples as a module.", {"sample breaks125"}},
        {H::SYNTH, "lpf", "filter lowpass", "Takes away what is above this frequency. res and slope go under it.", {"lpf 800", "lpf 500 follow env .5"}},
        {H::SYNTH, "hpf", "filter highpass", "Takes away what is below this frequency.", {"hpf 200"}},
        {H::SYNTH, "bpf", "filter bandpass", "Leaves only what is around this frequency.", {"bpf 800"}},
        {H::SYNTH, "drive", "distortion", "Drives the sound, from warm to harsh.", {"drive .4"}},
        {H::SYNTH, "fold", "distortion wavefolder", "Folds the wave over: more and more overtones.", {"fold .4"}},
        {H::SYNTH, "crush", "bitcrush lofi", "Fewer bits: 16 is clean, 4 is rough.", {"crush 6"}},
        {H::SYNTH, "chorus", "wide", "Makes it wide and moving.", {"chorus .4"}},
        {H::SYNTH, "room", "reverb hall space", "How much reverb. size goes under it.", {"room .3"}},
        {H::SYNTH, "delay", "echo", "Echoes. time and feedback go under it.", {"delay .3"}},
        {H::SYNTH, "env", "envelope adsr mover", "Moves a knob with every note. Write follow env .5 behind the knob it should move.", {"env"}},
        {H::SYNTH, "lfo", "wobble mover", "Moves a knob round and round. The number is how many bars it takes.", {"lfo 2"}},
        {H::SYNTH, "drift", "random mover", "Moves a knob slowly and by chance.", {"drift 4"}},
        {H::SYNTH, "out", "level envelope output", "The end of the sound: its level, and attack, decay, sustain and release under it.", {"out .8"}},

        // ---- words inside a value, and lines under a module
        {H::DETAIL, "knob", "hardware turn", "One of the eight knobs moves this value, between the two ends you write.", {"lpf knob 1 200 to 4000", "gain * knob 2 0 to 1.5 at 1"}},
        {H::DETAIL, "sine", "movement wobble lfo", "Moves the value up and down in a soft wave, between two ends, over so many bars.", {"lpf sine 200 to 900 over 8", "pan sine 0 to 1 over 4"}},
        {H::DETAIL, "cosine", "movement wobble", "Like sine, but it starts at the top.", {"lpf cosine 200 to 900 over 8"}},
        {H::DETAIL, "saw", "movement rise build up", "Moves the value up steadily and starts again. Good for a build-up.", {"hpf saw 100 to 4000 over 8"}},
        {H::DETAIL, "isaw", "movement fall", "Moves the value down steadily and starts again.", {"lpf isaw 200 to 4000 over 4"}},
        {H::DETAIL, "tri", "movement", "Moves the value up and down in straight lines.", {"lpf tri 200 to 2000 over 4"}},
        {H::DETAIL, "square", "movement switch", "Jumps between the two ends.", {"lpf square 400 to 4000 over 1"}},
        {H::DETAIL, "rand", "movement random", "Another value every time, between the two ends.", {"gain rand .6 to 1", "notes rand 0 to 7 steps 8"}},
        {H::DETAIL, "drift", "movement random slow", "Wanders slowly between the two ends.", {"pan drift .2 to .8 over 2"}},
        {H::DETAIL, "over", "bars long", "How many bars the movement takes.", {"lpf sine 200 to 900 over 8"}},
        {H::DETAIL, "to", "range", "Between the two ends of a movement or a knob.", {"lpf sine 200 to 900 over 8"}},
        {H::DETAIL, "at", "knob", "Where the knob was left.", {"lpf knob 1 200 to 4000 at 900"}},
        {H::DETAIL, "control", "sidechain duck pump", "The others dip at every note of this part. release under it is how long.", {"sidechain control"}},
        {H::DETAIL, "low", "bass eq", "The bass of everything, in dB.", {"global\n  low 2"}},
        {H::DETAIL, "mid", "eq", "The middle of everything, in dB.", {"global\n  mid -1"}},
        {H::DETAIL, "high", "treble eq", "The treble of everything, in dB.", {"global\n  high 1"}},
        {H::DETAIL, "follow", "env lfo mover modulation", "Lets env, lfo or drift move this knob. The number is how far, and minus is down.", {"lpf 600 follow env .4"}},
        {H::DETAIL, "into", "send route", "Sends this source past the effects before that one.", {"into out"}},
        {H::DETAIL, "res", "resonance filter", "Makes the filter whistle at its edge.", {"res .3"}},
        {H::DETAIL, "size", "room", "How big the room is, from 0 to 1.", {"size .8"}},
        {H::DETAIL, "rate", "chorus", "How fast it moves.", {"rate .5"}},
        {H::DETAIL, "shape", "lfo", "sine, tri, saw, square or random.", {"shape tri"}},
        {H::DETAIL, "n", "sample number", "Which sample of the folder, counted from 0.", {"n 2"}},
        {H::DETAIL, "begin", "sample start", "Where in the sample to start, from 0 to 1.", {"begin .25"}},
        {H::DETAIL, "end", "sample stop", "Where in the sample to stop, from 0 to 1.", {"end .5"}},
        {H::DETAIL, "tune", "pitch keys", "Up or down by keys.", {"tune 7"}},
        {H::DETAIL, "octave", "pitch", "Up or down by octaves.", {"octave -1"}},
        {H::DETAIL, "detune", "wide", "A little out of tune. Two of the same then sound wide.", {"detune .1"}},
        {H::DETAIL, "width", "pulse", "How wide the pulse is. .5 is a square.", {"width .3"}},
        {H::DETAIL, "spread", "super", "How far the saws are apart.", {"spread .4"}},
        {H::DETAIL, "ratio", "fm", "How the two waves relate. Whole numbers ring true, others clang.", {"ratio 3"}},
        {H::DETAIL, "depth", "fm", "How much one wave bends the other.", {"depth 4"}},
        {H::DETAIL, "colour", "noise", "1 is bright, 0 is dark.", {"colour .4"}},
        {H::DETAIL, "slope", "lpf filter", "steep or soft.", {"slope soft"}},
        {H::DETAIL, "sustain", "envelope", "How high a note stays while it is held, from 0 to 1.", {"sustain .5"}},
        {H::DETAIL, "attack", "envelope", "How many seconds it takes to come up.", {"attack .05"}},
        {H::DETAIL, "decay", "envelope", "How many seconds it takes to fall after that.", {"decay .3"}},
        {H::DETAIL, "release", "envelope", "How many seconds it takes to die away, or how long a dip lasts.", {"release .3"}},
        {H::DETAIL, "level", "loud", "How loud this source is, from 0 to 1.", {"level .8"}},
        {H::DETAIL, "time", "delay", "Between two echoes, in seconds.", {"time .25"}},
        {H::DETAIL, "feedback", "delay", "How long the echoes go on.", {"feedback .5"}},
    };
    return all;
}

inline bool among(const std::string& word, const std::string& all) {
    std::istringstream in(all);
    for (std::string w; in >> w;) if (w == word) return true;
    return false;
}

// The entry for a word, in a sound of your own or anywhere else.
inline const Help* helpFor(const std::string& word, bool synth = false, bool value = false) {
    const std::vector<Help::Group> order = synth ? std::vector<Help::Group>{Help::SYNTH, Help::DETAIL} : value ? std::vector<Help::Group>{Help::DETAIL}
        : std::vector<Help::Group>{Help::NOTES, Help::EFFECTS, Help::CHANGES, Help::CHANCE, Help::PIECE, Help::DETAIL};
    for (Help::Group g : order) for (const Help& h : helps()) if (h.group == g && h.word == word) return &h;
    if (synth || value) return nullptr;
    auto same = CONTROLS.find(word);           // cutoff is lpf
    if (same != CONTROLS.end())
        for (const Help& h : helps()) {
            auto it = CONTROLS.find(h.word);
            if (h.group == Help::EFFECTS && it != CONTROLS.end() && it->second.name == same->second.name) return &h;
        }
    for (const Help& h : helps()) if ((h.group == Help::NOTES || h.group == Help::CHANGES) && among(word, h.also) && (SOURCES.count(word) || CHANGES.count(word))) return &h;
    return nullptr;
}

// ---- what fits here

struct Offer {
    std::string put, name, says;               // put: what goes into the code
    size_t from = 0;                           // it replaces what is between here and the cursor
    bool goesOn = false;                       // a value comes after it
};

// What there is besides the language
struct Names {
    std::vector<std::string> samples, synths, parts, scenes;
};

inline std::vector<Offer> offersAt(const std::vector<std::string>& code, int line, int column, const Names& around) {
    if (line < 0 || line >= int(code.size())) return {};
    const std::string& whole = code[size_t(line)];
    const size_t at = std::min(size_t(std::max(column, 0)), whole.size());
    auto letter = [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '#' || c == '_'; };
    if (Compiler::comment(whole) < at || (at < whole.size() && letter(whole[at]))) return {};
    size_t from = at;
    while (from > 0 && letter(whole[from - 1])) from--;
    const std::string token = whole.substr(from, at - from);
    if (!token.empty() && isdigit(static_cast<unsigned char>(token[0]))) return {};

    auto indentOf = [&](size_t i) { return std::min(code[i].find_first_not_of(' '), code[i].size()); };
    auto firstWord = [&](size_t i) { const size_t a = indentOf(i); return code[i].substr(a, code[i].find_first_of(" :", a) - a); };
    const size_t indent = std::min(whole.find_first_not_of(' '), at);
    int head = line, parent = -1;
    if (indent > 0) {
        for (head = line - 1; head >= 0; head--) {
            const size_t its = indentOf(size_t(head));
            if (its == code[size_t(head)].size()) continue;            // an empty line
            if (its < indent && parent < 0) parent = head;
            if (!its) break;
        }
        if (head < 0 || parent < 0) return {};
    }
    const std::string top = firstWord(size_t(head)), over = parent > 0 && parent != head ? firstWord(size_t(parent)) : "";
    const bool under = indent > 0;
    enum { PART, IN_SYNTH, IN_SCENE, IN_GLOBAL, IN_KEY } where = !Compiler::partName(code[size_t(head)]).empty() ? PART : top == "synth" ? IN_SYNTH
        : top == "scene" ? IN_SCENE : top == "global" ? IN_GLOBAL : top == "key" ? IN_KEY : PART;

    // ---- everything that could stand here
    struct Could { std::string put, also, says; bool goesOn; };
    std::vector<Could> could;
    auto help = [&](const Help& h, bool goesOn) { could.push_back({h.word, h.also, h.says, goesOn}); };
    auto groups = [&](std::initializer_list<Help::Group> all) {
        for (Help::Group g : all) for (const Help& h : helps()) if (h.group == g && h.word != "part") help(h, h.examples[0] != h.word);
    };
    auto word = [&](const std::string& w, bool synth, bool value) { if (const Help* h = helpFor(w, synth, value)) help(*h, true); else could.push_back({w, "", "", true}); };
    auto names = [&](const std::vector<std::string>& all, const std::string& says) { for (const std::string& n : all) could.push_back({n, "", says, false}); };
    auto sounds = [&] {
        names(around.synths, "a sound of your own");
        for (const Kind& k : kinds()) if (k.ready) could.push_back({k.word, "synth", "a synth", false});
        names(around.samples, "samples");
    };

    // The line itself, or what is after "every 4: "
    size_t start = indent;
    if (under) for (size_t c = whole.find(": "); c != std::string::npos && c < from; c = whole.find(": ", c + 1))
        if (BLOCKS.count(whole.substr(start, whole.find_first_of(" :", start) - start))) start = std::min(whole.find_first_not_of(' ', c + 1), at);
    const bool first = from == start;
    if (first) {
        if (token.empty()) return {};
        if (!under) groups({Help::PIECE});
        else if (where == IN_SYNTH) {
            if (parent == head) {
                groups({Help::SYNTH});
                for (const Kind& k : kinds()) if (k.ready) could.push_back({k.word, "synth", "a synth of SuperDirt as a module", true});
            } else if (const Kind* k = kindOf(over)) {
                for (size_t i = k->bare ? 0 : 1; i < k->dials.size(); i++) word(k->dials[i].word, true, false);
                if (k->role == Kind::SOURCE) word("into", true, false);
            }
        } else if (where == IN_GLOBAL) for (const char* w : {"compress", "low", "mid", "high"}) { if (parent == head) word(w, false, false); }
        else if (where == IN_SCENE && parent == head) names(around.parts, "a part");
        if (where == IN_GLOBAL && over == "compress") for (const char* w : {"attack", "release"}) word(w, false, true);
        if (where == PART || where == IN_KEY || (where == IN_SCENE && parent != head)) {
            auto details = DETAILS.find(over);
            if (details != DETAILS.end()) for (auto& d : details->second) word(d.first, false, true);
            else groups({Help::NOTES, Help::EFFECTS, Help::CHANGES, Help::CHANCE});
        }
    } else {
        const size_t stop = whole.find_first_of(" :", start);
        std::string main = whole.substr(start, stop - start);
        size_t value = std::min(whole.find_first_not_of(' ', stop), at);
        const size_t colon = whole.find(':');
        if (!under && where == PART && colon < from) { main = "sound"; value = std::min(whole.find_first_not_of(' ', colon + 1), at); }
        std::string before = whole.substr(value, from - value), last;
        { std::istringstream in(before); for (std::string w; in >> w;) last = w; }
        std::string bare = before;
        bare.erase(0, std::min(bare.find_first_not_of("<[ "), bare.size()));

        // Nothing there yet: examples of what can be
        const bool synth = where == IN_SYNTH && under;
        if (token.empty() && value == at && whole[from - 1] == ' ') {
            const Help* h = helpFor(main, synth, where == IN_GLOBAL && under);
            if (!under && where != PART && top != "scale") h = nullptr;
            if (!under) for (const Help& each : helps()) if (each.group == Help::PIECE && each.word == main) h = &each;
            std::vector<Offer> all;
            if (h) for (const std::string& e : h->examples)
                if (e.compare(0, main.size() + 1, main + " ") == 0 && e.find('\n') == std::string::npos)
                    all.push_back({e.substr(main.size() + 1), e.substr(main.size() + 1), all.empty() ? h->says : "", at, false});
            if (all.size() || main != "sound") return all;
        }
        if (main == "scale") {
            const size_t gap = whole.rfind(' ', from ? from - 1 : 0);
            if (!before.empty() && gap != std::string::npos && !last.empty())
                for (const char* s : {"minor", "major", "minorpentatonic", "majorpentatonic", "dorian", "blues"}) could.push_back({s, "", "scale", false});
            if (!could.empty()) for (auto& s : SCALES) if (std::none_of(could.begin(), could.end(), [&](const Could& c) { return c.put == s.first; })) could.push_back({s.first, "", "scale", false});
        } else if (token.empty()) {
            return {};
        } else if (main == "sound") sounds();
        else if (main == "chords" || main == "chord") {
            int semitone;
            if (const size_t size = readNoteName(token, semitone))
                for (const char* c : {"", "m", "7", "m7", "maj7", "m9", "maj9", "9", "6", "m6", "sus2", "sus4", "7sus4", "add9", "madd9", "dim", "dim7", "m7b5", "aug"})
                    could.push_back({token.substr(0, size) + c, "", "chord", false});
        } else if (where == IN_SYNTH) {
            if (!under) return {};
            std::vector<std::string> movers, effects;
            for (int i = head + 1; i < int(code.size()) && (code[size_t(i)].empty() || code[size_t(i)][0] == ' '); i++) {
                if (const Kind* k = kindOf(firstWord(size_t(i)))) {
                    auto& list = k->role == Kind::MOVER ? movers : effects;
                    if (k->role == Kind::SOURCE || indentOf(size_t(i)) != indentOf(size_t(head + 1))) continue;
                    const int n = int(std::count_if(list.begin(), list.end(), [&](const std::string& s) { return s.compare(0, k->word.size(), k->word) == 0; }));
                    list.push_back(k->word + (n ? std::to_string(n + 1) : ""));
                }
            }
            if (last == "follow") names(movers, "moves this knob");
            else if (main == "into") names(effects, "goes there");
            else {
                const Kind* own = kindOf(main), *outer = kindOf(over);
                const Dial* dial = nullptr;
                if (parent == head && own && !own->bare) dial = &own->dials[0];
                else if (outer) for (const Dial& d : outer->dials) if (d.word == main) dial = &d;
                if (dial && dial->curve == Dial::CHOICE) names(dial->choices.empty() ? around.samples : dial->choices, "");
                else { word("follow", true, false); word("knob", false, true); }
            }
        } else if (where == IN_KEY && !under) {
            std::istringstream in(whole);
            std::string key, number, action;
            in >> key >> number >> action;
            const size_t place = whole.find(action, whole.find(number) + number.size());
            if (place >= from) for (auto& a : std::vector<std::pair<const char*, const char*>>{{"mute", "mutes a part, and brings it back"}, {"solo", "plays only this part"}, {"run", "runs a part"}, {"scene", "starts a scene"},
                    {"hold", "the lines under it count while the key is down"}, {"tap tempo", "tap the tempo with it"}, {"type", "types something"}, {"play", ""}, {"stop", ""}}) could.push_back({a.first, "", a.second, false});
            else if (action == "scene") names(around.scenes, "a scene");
            else if (action != "type") names(around.parts, "a part");
        } else if (where == IN_SCENE && parent <= head && under) names(around.parts, "a part");
        else if (under && main == "sidechain") { word("control", false, true); word("knob", false, true); }
        else if (under && (CONTROLS.count(main) || main == "notes" || main == "n")) {
            bool moving = false;
            std::istringstream in(before);
            for (std::string w; in >> w;) moving |= MOVEMENTS.count(w) > 0;
            if (moving) for (const char* w : {"to", "over", "at"}) word(w, false, true);
            else for (const char* w : {"sine", "saw", "isaw", "tri", "square", "rand", "drift", "cosine", "knob"}) word(w, false, true);
        }
    }

    // ---- what of that is meant: words that start like it, then what they are for
    std::vector<Offer> all;
    std::string low = token;
    for (char& c : low) c = char(tolower(c));
    auto starts = [&](const std::string& w) { return w.size() > low.size() && w.compare(0, low.size(), low) == 0; };
    auto add = [&](const Could& c) {
        if (c.put == token || std::any_of(all.begin(), all.end(), [&](const Offer& o) { return o.put == c.put; })) return;
        all.push_back({c.put, c.put, c.says, from, c.goesOn});
    };
    for (const Could& c : could) if (starts(c.put) || (low != token && c.put.compare(0, token.size(), token) == 0)) add(c);
    const bool complete = std::any_of(could.begin(), could.end(), [&](const Could& c) { return c.put == token; });
    if (low.size() >= 3 && !complete)
        for (const Could& c : could) {
            std::istringstream in(c.also);
            for (std::string w; in >> w;) if (w == low || starts(w)) { add(c); break; }
        }
    if (low.size() >= 3 && !complete) for (const Could& c : could) if (c.put.find(low) != std::string::npos) add(c);
    return all;
}
