# Proposal: parts, sounds, scenes and the library

Written on 2026-12-29 and changed the same day after your remarks. Sections 1
and 3 are built, and from section 2 opening a sound from the code. The rest is not built,
unless it says so.

## The idea people should get

**A part is a pattern that plays a sound. A scene picks parts. Global shapes the sum.**

| | Question | In the code |
| --- | --- | --- |
| Pattern | When, and which notes? | `notes 0 ~ 0 3`, `x*4` |
| Sound | What does it sound like? A synth or samples | `sound bass` |
| Part | The two together, with its settings | `bass` |
| Scene | Who plays now? | `scene drop` |
| Global | How does everything sound together? | `global` |

A synth and a folder of samples are the same thing to a pattern: a sound. They only
differ once you open them.

## 1. The code page

What is hard today: three kinds of blocks look the same, and a synth often has the
same name as its part. In `four scenes`, `kick`, `bass` and `stabs` each exist twice,
and the synth `hauler` isn't used by any part.

- **Scenes** move out of the text into a strip above it: `intro build drop break`. The
  one that plays is lit, the one that is coming fills up. Tapping one starts it.
- **Parts** have a bright name. Behind it are small marks, one for each scene, lit where
  the part plays. Tap a mark to put the part in or take it out.
- **Sounds stay open.** Each one sits right under the part that plays it, a step to the
  right, tied to it by a line and headed `sound of bass`. New ones are put there, and one
  key tidies an older piece. A sound that several parts use sits under the first and names
  the others. Sounds without a part come last, under `not used`.
- It stays one text file, in the same language.

### Copying

Hold a finger on something, or press one key with the cursor on it, and choose `copy`.

- **A whole scene:** `drop` becomes `drop2`, right next to it, with everything in it. It
  waits to be changed and doesn't start by itself.
- **A part into another scene:** pull its name onto that scene. It goes there with the
  lines it has in the scene you are in, such as `lpf 400`.
- **A part as a new one:** `bass` becomes `bass2`, with its own pattern. It shares the
  sound until you change that. Then it asks: for both, or only here?

## 2. From the code to the sound

- Tap the heading of a sound, or press a key on it: its modules or its samples open on
  the whole screen, and the part goes on playing. The top says `bass > sound`, and Escape goes back to the
  same line.
- `sound` and `scan` leave the top bar. What stays is `code` and `library`.
- A sound used by two parts says so, and offers a copy before you change it.

## 3. The library

One place for patterns, sounds, samples and pieces. It opens at the kind of thing the
cursor is on: on a melody you see melodies, on `sound` you see sounds.

- **You hear it in your piece.** A choice plays in time, in your scale, with the sound
  of the part, before you take it. Enter keeps it, Escape brings back what was there.
- **What you take is plain code.** It is copied into the piece, so changing the
  library never changes an old piece.
- **Saving:** one key, `keep`, wherever you are. On a pattern it keeps the pattern, on
  a sound the synth or the piece of a sample. It suggests a name.

Beats and melodies are different things, so they look and work differently.

### Beats: a row of steps

One line for each voice, such as `hats: [~ x]*4`, or a whole beat in several parts. A
simple one is also a row of 16 steps to tap. One that is more than that stays text.

### Melodies: a few lines of code

[Strudel](https://strudel.cc/workshop/first-notes/) makes melodies from a short motif in
steps of a scale, and then lets it develop: other notes each bar, a copy that comes a
little later and higher, a filter that wanders. A row of steps can't show that, code can.
So a melody in the library is a small segment of code, with one idea on each line:

```
arp
  notes 0 2 4 <7 9 6 8>    # the motif, its last note changes each bar
  scale a3 minor           # nothing is out of key
  off .125                 # a copy, a little later
    octave 1
    gain * .6
  every 4: reverse         # a surprise in the fourth bar
```

- **Every line can be switched off and on** with a tap while it plays. That is how you
  learn what it does. A line that is off stays, as a comment.
- **Four families:** bass lines, arpeggios, chords, leads. Each has segments from plain to
  rich, and every one is the plain motif with lines added.
- **They fit together.** One `scale a minor` at the top is for the whole piece. Bass
  lines follow the chords of another part, when they are written as chords.
- Everything in the example above works in the language of today.

### Four moves

They rewrite the code, so you see what happened, and undo brings it back.

| | On a beat | On a melody |
| --- | --- | --- |
| `fuller` | More hits | One more line, such as a copy or a second voice |
| `thinner` | Fewer hits | One line less, then fewer notes |
| `another` | Another one of the same kind | The same rhythm with other notes |
| `stranger` | Hits where you don't expect them | A line that surprises: `every`, `off`, `sometimes`, `drift` |

## 4. Global

**Built on 2026-12-29.**

A fifth view under the code, next to `scenes`, and a block in the code:

```
global
  compress .4
  low 2
  mid 0
  high -1
```

- **Compressor** with one main knob, and more behind it. **Equalizer:** low, mid, high, in dB.
- **Scope:** how loud everything was in the last bars, with a line at the most that fits.
  What goes over it is in the signal colour, and a lamp stays lit until you tap it.
- A limiter already sits at the end, so today too much is squashed instead of
  clipped. The scope has to measure before it, or it would never show anything.

## 5. Compressor and sidechain in parts

**Built on 2026-12-29.** You choose the part that leads in the view `global`, or write it.

```
kick: 909*4
  sidechain control

bass
  notes 0 ~ 0 3
  sound bass
  compress .3
  sidechain .5
```

- `sidechain control` makes the others dip when this part plays. One part at a time:
  switching it on takes it from the one that had it.
- Switching it on writes `sidechain .5` into every part with `notes` or `chords` that has
  no such line. You see it in the code and can change it or delete it. Beat parts dip only
  if you write it there.
- `release` under it sets how long the dip lasts.

### What it costs

One listener follows the kick and writes down a single number. Every other part only
turns itself down by that number, so there is no second compressor in each part, and
nothing is kept in memory. Measured on the Pi on 2026-12-29, without sound going
through, as a share of one processor core:

| | Processor | Memory |
| --- | --- | --- |
| **One listener, 11 parts that dip** | **0.7%** | nothing measurable |
| A sidechain compressor in each of 11 parts | 1.3% | nothing measurable |
| An own `compress` in each of 12 parts | 1.4% | nothing measurable |
| The first and the third together | 1.7% | nothing measurable |

A part without `compress` or `sidechain` gets neither, so it costs nothing.

## Order

1. The code page: scenes in a strip, marks, sounds under their parts, copying, and
   opening a sound from its part.
2. The library: melodies as code, beats as steps, the four moves, then `keep`.
3. Global, `compress` and `sidechain`.
