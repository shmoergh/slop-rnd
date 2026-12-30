# The slop2 language

Every line is a word and its value. Lines indented under a line belong to it.
There are no quotes, dots or commas to get wrong.

```
tempo 124

kick: 909*4

bass
  notes ~ 0 ~ 0 [-1 0] ~ 2 0
  scale a1 minor
  sound supersquare
  lpf sine 200 to 900 over 8
  every 4
    fast 2
```

- A **part** starts at the left edge with its name. `kick: 909*4` is short for
  `kick` with `sound 909*4` under it.
- `sound`, `notes`, `chords`, `scale`, `root` and `rhythm` can come in any
  order. Everything else works from top to bottom.
- `tempo` is in beats per minute, with four beats to a bar.
- `#` after a space starts a comment.
- When something is wrong, a message appears under that line, and what was
  playing before goes on.

## Rhythms

A value fills one bar, and its steps share it equally.

| | |
| --- | --- |
| `bd cp` | One after the other |
| `~` or `-` | Silence |
| `[bd cp]` | Several in the time of one |
| `<bd cp>` | A different one each bar |
| `bd*4` `bd/2` | Faster, slower |
| `bd!3` `bd@3` `bd _` | Three times; three times as long; twice as long |
| `bd?` `bd?.2` | Sometimes left out: half the time, 20% of the time |
| `bd(3,8)` `bd(3,8,2)` | 3 hits spread over 8 steps; starting 2 steps in |
| `[bd, hh*8]` | Both at once |
| `[bd \| cp]` | Picks one each bar |
| `{a b c}%4` | 4 steps a bar, going round |
| `0 .. 7` | Counts from 0 to 7 |
| `808oh:1` | Sample number 1 of that sound |

Numbers after `*`, `/`, `:` and inside `( )` can be patterns too: `bd*<2 4>`.

## Sounds and pitch

| | |
| --- | --- |
| `sound bd cp` | A folder of samples or a synth |
| `n 0 3 5` | Sample numbers |
| `notes c4 eb4 g4` | Note names; middle C is `c4` |
| `notes 0 2 4` | Steps of the scale, or keys above the root without a scale |
| `scale a1 minor` | Root and scale; both can be patterns: `scale <a1 f1> minor` |
| `root a1` | Only the root |
| `chords am7 fmaj7` | Chords; with `notes 0 1 2` as well, the numbers pick their notes |
| `rhythm x ~ x x` | When to play |
| `euclid 3 8` | The same as a rhythm of `x(3,8)` |
| `octave 1` `transpose 7` `add 2` | Up by octaves, keys, or steps of the scale |

`scale a minor` at the left edge, on a line of its own like `tempo`, is the scale of the
whole piece. Every part that has no `scale` or `root` of its own reads its numbers in it:

```
tempo 124
scale a minor

lead
  notes 0 2 4 7
  sound supersaw
```

One sound goes along with the rhythm of the notes, and one note with the rhythm
of the sounds.

## Your own sounds

```
synth hauler
  saw .8
  saw .8
    detune .12
  lpf 550 follow env .4
    res .3
  drive .2
  env
    decay .3
  out .8

bass
  notes 0 ~ 0 3
  root a1
  sound hauler
```

The `sound` page on the screen draws this as modules and wires, and writes it
back. What makes sound is mixed, goes down through the effects in their order,
then `room` and `delay`, then `out`.

| | |
| --- | --- |
| `saw` `tri` `sine` `pulse` `super` `fm` `noise` `sample` | Make sound; the value is the level, or the folder for `sample` |
| `supersaw` `superpiano` and other synths of SuperDirt | Make sound too, with their own knobs |
| `lpf` `hpf` `bpf` `drive` `fold` `crush` `chorus` | Shape it |
| `room` `delay` | Put it in a space; one of each |
| `env` `lfo` `drift` | Move knobs; `lfo 2` takes 2 bars |
| `out` | The level, `attack`, `decay`, `sustain` and `release` |

- `follow env .4` lets a knob be moved by `env`: by 40% of its way, or down with
  `-.4`. A knob can follow up to three.
- The second `saw` is called `saw2`, the second `env` is `env2`.
- `into out` under a source sends it past the effects before that one.
- `lpf 900` in a part turns the first knob of the `lpf` in its sound. The same
  goes for `res`, `hpf`, `bpf`, `crush`, `shape` (the `drive`), `begin`, `room`,
  `size`, `delay`, `delaytime`, `delayfeedback`, `attack`, `decay` and `release`.
- `slope soft` under `lpf` makes it the gentler filter that parts use.
- A sound made of samples only plays them to their end, unless there is a `length`.
- `begin` and `end` under `sample` keep only a piece of it, from 0 to 1. `slice` in a
  part then cuts that piece.
- A sound of your own wins over a folder of samples with the same name.

## Settings

`gain` `pan` `speed` `length` (seconds) `legato` `attack` `release` `room`
`size` `delay` `delaytime` `delayfeedback` `lpf` `res` `hpf` `bpf` `crush`
`coarse` `shape` `distort` `squiz` `vowel` `begin` `end` `cut` and the others
SuperDirt has.

- `gain .8 .5` can be a pattern.
- `gain * .8` and `speed + 1` change what is there already.
- `lpf sine 200 to 900 over 8` moves over 8 bars. Movements: `sine` `cosine`
  `saw` `isaw` `tri` `square` `rand` `drift`, and `knob`, see below.
- `notes rand 0 to 7 steps 8` takes 8 values a bar from a movement.

**Louder and quieter by itself**, right under a part, not inside its rhythm:

```
kick: 909*4
  sidechain control
    release .3

bass
  notes 0 ~ 0 3
  sound supersaw
  compress .3
  sidechain .5
```

- `compress .3` evens out how loud a part is, from 0 to 1. `attack` and `release` under
  it say in seconds how fast it takes hold and lets go: `.01` and `.15` without them.
- `sidechain control` makes the others dip at every note of this part, however loud it is.
  `release` under it is how long the dip lasts, in seconds: `.25` without it. They stay
  down for the first quarter of that and come back in the rest. Only one part can do it: run a second one, and the
  first one loses its line.
- `sidechain .5` is how far this part dips, from 0 to 1. The first time a part gets
  `sidechain control`, every other part with `notes` or `chords` gets this line. Change it
  or delete it as you like. Beats dip only if you write it there.

### More than twelve parts

There are twelve sets of `room`, `delay`, `compress` and `sidechain`. When more parts are heard at
once, those without any of these share a set, which changes nothing in their sound. Only when more than
twelve use them do two parts change each other's effects, and then the screen says which.
They still share a level in the mixer when they share a set.

### Mute and solo

```
kick: bd*4
  mute
bass
  solo
  notes 0 0 3 5
```

A word alone on the line under the name of the part. A part with `mute` is silent and
goes on counting. While a part has `solo`, only the parts with `solo` are heard. The mixer, the
`mute` button and the keys write these words and take them away, and undo does too.

A part stays muted when the scene changes. `solo` counts only in scenes that the part plays in.

## Everything together

```
global
  compress .4
    attack .02
    release .2
  low 2
  mid 0
  high -1
```

`low`, `mid` and `high` are in dB, from -24 to 24. Every value is a single number or a
[knob](#knobs). It counts as soon as you run it, and is gone when you delete it. The
view `global` under the code writes it for you.

## Knobs

There are eight. A knob moves a value while the music plays:

```
bass
  notes 0 ~ 0 3
  sound supersaw
  lpf knob 1 200 to 4000
  room knob 2
```

- Connect the first four by touch: pull a line from a free square at the right of
  the code to a setting, such as `lpf`. The knob gets usual ends, which you can
  change in the code. A setting with a pattern keeps it, and gets a line below:
  `gain * knob 1 0 to 2 at 1`. Tap a square twice to take its knob off. The value
  stays where it was.
- Turn them on the screen, under `knobs`, or with any USB MIDI controller. The
  first real knob you turn becomes knob 1, the next one knob 2. To choose, keep a
  finger on a knob or its square on the screen and turn the real one.
- `200 to 4000` is how far it goes. Without it, from 0 to 1. Ends that are far apart
  go by ratio, as ears do.
- Where it was left is written behind it: `lpf knob 1 200 to 4000 at 900`. Change
  that number and run the part, and the knob goes there.
- One knob can be in several places, each with its own ends.
- They work in the modules of a sound too: `lpf knob 1 200 to 4000 follow env .4`.
- `lpf`, `res`, `hpf`, `bpf`, `gain` and the modules of your sounds move notes that
  already sound. Everything else changes with the next note.

## Scenes

A scene names the parts that play. Lines under a part apply only in that scene:

```
scene intro
  hats
  stabs
    lpf 400

scene drop
  kick hats
  bass: gain * 1.1
  stabs
```

- Tap a scene in the strip above the code, or press its key. It starts at the next
  bar, and until then it fills up. Pressing another one in the meantime takes its
  place.
- The first scene gets F2, the next one F3 and so on. A key with
  [another job](#keys) is skipped. `key 9 scene drop` puts one on a key of your choice.
- The text of a scene is hidden until you hold a finger on it and choose `edit`. The marks
  behind the parts change it too, see [touch](../ui/README.md).
- A part is written once. Change the bass and run it, and it is changed in every scene.
- The other parts go on in silence, so they are at the right place when they return.
- You can mute and unmute as always. A muted part stays muted in every scene, until you
  take `mute` away.
- A scene that you change counts from when you run it.
- `play` starts a piece that has scenes with the first one.
- Several parts can share a line. What is under that line is for all of them.

## Keys

F2 to F12 are yours. Their jobs are part of the piece:

```
key 2 mute kick
key 3 solo bass
key 4 tap tempo
key 5 hold
  hurry 2
key 6 type [~ cp]*2
```

| | |
| --- | --- |
| `mute kick` | Mutes the part and brings it back; starts it when it isn't playing |
| `solo bass` | Only this part; again for all |
| `run bass` | Runs it as it is written now |
| `scene drop` | Starts that scene |
| `hold` | The lines under it apply while the key is down; `hold bass` for one part |
| `tap tempo` | From the third tap on, and writes it into the code |
| `type [~ cp]*2` | Types that at the cursor |
| `play` `stop` | Like the buttons on the screen |

## Changes

| | |
| --- | --- |
| `fast 2` `slow 2` `hurry 2` | `hurry` also raises the pitch |
| `early .25` `late .25` | In bars |
| `reverse` `palindrome` | Every bar; every other bar |
| `swing 8` | Delays every second 16th; `swing 8 .3` for more |
| `repeat 2` | Every note twice, in its own time |
| `iter 4` `shuffle 4` `scramble 4` `linger .25` | Rearrange the bar |
| `echo 3 .125 .6` | How many, how far apart, how much quieter each time |
| `drop .3` `mask <1 0>` | Leave out some notes; some bars |
| `chop 4` `striate 4` `slice 8 0 3 2` `loopat 2` | Cut and fit samples |

## Now and then

These need lines under them, or one after a colon: `every 4: fast 2`.

| | |
| --- | --- |
| `every 4` | The last of every 4 bars |
| `sometimes` `often` `rarely` `chance .1` | Some of the notes |
| `bars .3` | Some of the bars |
| `when <0 0 1>` | Where the pattern is not 0 |
| `chunk 4` | A quarter of the bar, the next one each time |
| `off .125` | A copy, that much later |
| `layer` | A copy at the same time |
| `right` | The plain part on the left, the changed one on the right |
| `inside 2` | As if the bar were half as long |

The ideas come from [TidalCycles](https://tidalcycles.org) and
[Strudel](https://strudel.cc). The code is our own: `ui/language.hpp` reads the
language, `ui/pattern.hpp` makes the music and `ui/player.hpp` plays it.
