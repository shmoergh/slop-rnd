# Plan

Draft 2, 2026-12-26. Builds [the spec](spec.md) in stages. Each one ends with
something you can play, and the next starts only when its test passes.

**Software first, on what is on the desk:** the Pi, its touchscreen, headphones,
and an ordinary keyboard or the Mac, as now. Nothing is ordered before part 2.

The evenings are estimates of your time. Writing the software is my part.

## Part 1: the software

| Stage | Your evenings | You end up with |
| --- | --- | --- |
| 1. Play it like an instrument | 2 | Keys and knobs that do what you want |
| 2. Scenes | 2 | A set you can play |
| 3. Sounds and samples | 4 | A sample set and synths we may share |
| 4. First mission | 4 | A friend makes a beat alone |
| 5. Live with it | 4 | Software you trust |

That is about 16 evenings. At one or two a week it takes until about the end of March 2027.

### 1. Play it like an instrument

**Built on 2026-12-26, waiting for your half an hour.** Knobs are heard after 9 ms, at
worst 11. One real knob turned them on 2026-12-29: the volume knob of a Jedel KL81
keyboard, only for testing. Not tried yet with a real MIDI controller.

- **Me:** read an ordinary keyboard directly, because today's way can't see keys
  like Ctrl+Enter; typing from the Mac keeps working. Pause, stop, back to safety,
  `key` and closing brackets. `knob`, on the screen and from USB MIDI, with a
  direct way to the sound. Split `main.cpp`, write down the messages to the sound
  engine, choose the licence.
- **You:** play with it and say what gets in the way.

**Test:** half an hour of playing without reaching for the Mac's help. A knob on a
long note is heard within 20 ms, measured. No dropouts while turning.

### 2. Scenes

**Built on 2026-12-26, waiting for your four scenes.** Switching twelve times on the
Pi gave no dropouts.

- **Me:** `scene` in the language and on the keys, how a coming scene is shown.
- **You:** turn a piece of yours into four scenes.

**Test:** a ten-minute set with only keys and knobs, no typing.

### 3. Sounds and samples

- **Me:** drums, basses, pads and keys from its own modules. The volume dip on the
  kick and the limiter.
- **Me:** the sample set, about 150 to 200 files, sorted into folders with short
  names, equally loud, and small enough to load at once:

  | What | From |
  | --- | --- |
  | Acoustic drum kit | [Virtuosity Drums](https://versilian-studios.com/virtuosity-drums/), CC0 |
  | Percussion, keys, strings, odd instruments | [VCSL](https://github.com/sgossner/VCSL), CC0 |
  | Electronic drums | Recorded from our own synths |
  | Breaks to slice | Played by our own engine with the acoustic kit |
  | Textures, noises, voices | Single CC0 files from [Freesound](https://freesound.org), each checked |

- **You:** listen and throw out what you don't like. This needs your taste more than anything else here.

**Test:** a whole piece plays without a single SuperDirt sample, and you like it at
least as much as the old one. Every file in the set has its source and licence on
the list.

### 4. First mission

- **Me:** the mission, the cards for the words in it, the start-up sequence and the
  small details of the world.
- **You:** find three people who can code and don't make music. Watch them, and
  don't help.

**Test:** two of the three make a beat of their own in 15 minutes, alone.

### 5. Live with it

- **You:** make two or three real pieces, and note every annoyance.
- **Me:** fix them. Nothing new gets added.

**Test, and the gate to part 2:** one hour without a dropout. The plug is pulled 20
times while playing, and your work is there every time. You'd play it for friends
as it is.

## Part 2: the unit

Planned in detail at the gate, when we know which keys and knobs you really use.
Roughly: try the layout on paper, order, build a first deck, build the final one,
film it. As a first guess that is 20 evenings, so the film is more likely in
summer 2027 than in spring.

## After the film

1. **Others can build it.** Files, guide, a card image to download. *Test: a
   stranger builds a working deck.*
2. **Pieces to share,** projector, other colours.
3. **Real code** in the language, and cards for every word.
4. **Extensions:** sounds and words first, then sound modules, then screens. Then
   the library and updates.
5. That is **1.0**. After it: the ship's computer, listening ahead, a view for the
   audience, the kit with its own circuit board.

Some of this needs no deck and could come before part 2. That is a choice to make
at the gate, not before.

## What could go wrong

| Risk | What we do |
| --- | --- |
| Something new and exciting comes up | It goes on the list "after the film" |
| Part 1 never feels finished | The gate is a fixed test, not a feeling. Stage 5 adds nothing new |
| The deck shows that the software is wrong for it | Actions and knobs are separate from the keys they sit on, so they can move |
| The mission bores people | Three real testers, before anything is built around it |
