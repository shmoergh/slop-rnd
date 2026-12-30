# UI

A live-coding editor for the Pi's upright 800×1280 screen, in C++ without any
libraries. It draws a grid of 57 × 45 characters straight to the framebuffer in
Terminus (from the Pi's `console-setup` fonts) and reads the touchscreen
directly. `mockup.py` made the original design, `mockup-v1.png`.

| File | |
| --- | --- |
| `pattern.hpp` | Patterns: which notes there are in a span of time |
| `language.hpp` | Reads the [language](../docs/language.md) and makes patterns of it |
| `patch.hpp` | Reads, writes and changes the `synth` blocks: modules, knobs and wires |
| `schematic.hpp` | Draws them |
| `details.hpp` | The colours, a canvas, and small things to draw: stripes, plates, signs |
| `live.hpp` | The eight knobs, and how they reach notes that already sound |
| `player.hpp` | Sends the notes to SuperDirt, 120 ms ahead of time, from its own thread; pauses, stops |
| `editor.hpp` | The text: cursor, selection, brackets in pairs, undo |
| `keyboard.hpp` `midi.hpp` | What keys and controllers send, and the keyboard layouts |
| `screen.hpp` `text.hpp` | The grid of characters |
| `sample.hpp` `scanner.hpp` | Reads samples and draws them |
| `shelf.hpp` `stick.hpp` | The pieces and takes on the card, and a copy of all of it on a USB stick |
| `app.hpp` | The editor as a whole; its functions are in the next ones |
| `play.hpp` | Running code, saving, back to safety |
| `devices.hpp` | Finds and reads the touchscreen, keyboards and controllers |
| `menus.hpp` | The bars at the top and the bottom of every page |
| `sockets.hpp` `connect.hpp` | What a knob can turn, and connecting it by touch |
| `order.hpp` | Which sound belongs to which part, who plays in a scene, and changing that in the text |
| `patterns.hpp` | The beats, melodies and sounds of the library, the four moves, steps to tap |
| `strip.hpp` | The strip of scenes, the marks, the headings of sounds, copying |
| `code_page.hpp` `panel.hpp` `scenes.hpp` `mixer.hpp` `global.hpp` | The code, and the part, knobs, mixer and everything together under it |
| `words.hpp` `help.hpp` | What every word means and what fits where; the list while typing and the view `help` |
| `finder.hpp` | What surrounds the code: levels, stripes, corners, mistakes; and the dials |
| `meters.hpp` | Asks the sound engine how loud it is and for the wave |
| `library_page.hpp` | The library, and trying things in the piece |
| `sound_page.hpp` `scan_page.hpp` `files_page.hpp` `intro.hpp` | The other pages, and the start |
| `power.hpp` | Turning it off |
| `touches.hpp` | What a finger can do on every page, for `help` and F1 |
| `main.cpp` | Starts it |
| `test.cpp` | Checks the language, the synths and the player, on a Mac too: `make test` |
| [`screen-tests/`](screen-tests/README.md) | Use the whole program on a Mac the way a person does |

A part is a name at the left edge with the lines indented under it. Bright is the
part you are in, amber is playing, dim is muted or not started. The six steps at
the left edge of the screen show how loud a playing part is, up to -6 dB. A muted
part has stripes. The part you are in has corners around it, and says `CHANGED`
until you run it again. When you run it, light runs down through it once.

**Scenes** are in the strip above the code, each with its key. The one that plays is
lit, the next one fills up. A missing corner means that its text was changed and not
run yet. Their text is hidden until you hold a finger on one and choose `edit`. It
goes again when the cursor leaves it, or with Escape.

**Marks** behind the name of a part show the scenes it plays in, by their first
letters. The bright ones are of the scene that plays.

**Sounds** stand under the part that plays them, tied to it by a line. `sound of bass`
is how the line `synth bass` looks until the cursor is on it. One that several parts
play is under the first and names them all. `NOT USED` is one that no part plays.

A line across the screen closes the code. Half a line of code shows above it when there
is more to scroll to. Messages stand on that line for a few seconds.

The line above the panel is the sound that comes out. In a pause it is striped on
every page, and says for how long.

A mistake has a wavy line under the word, and says why on a plate that floats over
the code: `NO SETTING CALLED HURY. HURRY?` It goes when you change the part, or
when you tap it.

| | Keyboard on the Pi | From a terminal |
| --- | --- | --- |
| Run the part | Ctrl+Enter | Ctrl+E |
| Play and pause; plays everything at first, or the first scene | Ctrl+Space | Ctrl+P |
| Stop at once, back to bar 1 | Ctrl+. | Alt+. |
| Back to safety: the last version that played for 8 bars | Ctrl+Shift+. | Ctrl+R |
| Mute or unmute the part: writes `mute` under its name, or takes it away | Ctrl+M | Ctrl+T |
| Turn it off, after asking | Ctrl+Q | the same |
| Undo, redo | Ctrl+Z, Ctrl+Shift+Z | Ctrl+Z, Ctrl+Y |
| Select | Shift with the arrows, Ctrl+A | the same |
| Copy, cut, paste | Ctrl+C, Ctrl+X, Ctrl+V | the same |
| Your own [keys](../docs/language.md#keys) | F2 to F12 | the same; `hold` lasts for a moment |
| Start a [scene](../docs/language.md#scenes) | F2 to F12, those without a job | the same |
| Library, sound page, scanner, files, and back | Ctrl+L, Ctrl+O, Ctrl+N, Ctrl+F | the same |
| Keep the pattern or the sound at the cursor in the library | Ctrl+K | the same |
| Keep a take, on any page | Ctrl+S | the same |
| Copy the part, sound or scene at the cursor | Ctrl+D | the same |
| Put each sound under its part | Ctrl+U | the same |
| Hide the panel under the code, and bring it back | Ctrl+B | the same |

The sign at the right end of the top bar turns the instrument off, after asking. For that
and for USB sticks, run [`10-from-the-screen.sh`](../bench/10-from-the-screen.sh) once.

The left Alt does the same as Ctrl, and is what the bar at the bottom shows:
`ALT+SPACE`. The right one types signs.
The light in the top bar flashes on every beat, stays on in a pause and is off
when nothing plays. The small bars next to it are how busy the sound engine was in
the last minute; twice as high is four times as much.

While you type, a list shows the words that fit there and what they do. It finds them by
what they are for too: `reverb` finds `room`. Tab takes the first one, the arrow down goes
to the others, and Escape closes the list. After a word it shows values to start from.
Enter is a new line, unless you chose something with the arrows. F1 opens `help` under the
code, which explains the word at the cursor. On an empty line it lists what you can touch,
on this page and the others. On every other page F1 shows that list.

The first three times you tap a scene or the name of a part, a line says that you can also
hold it. It stops as soon as you have.

An opening bracket brings its closing one along, and goes around a selection.

A USB keyboard can be plugged in at any time. Its layout is chosen by tapping
`keyboard us` at the bottom of the pieces in the library: `us`, `uk`, `de` or `hu`. The layout and the knobs of MIDI
controllers are kept in `~/.config/slop2/settings`.

A keyboard is only a keyboard: the knobs of the instrument will be connected to the Pi
or a Pico. Until then, the volume knob of one keyboard, the Jedel KL81, stands in for
them. It turns the knob with a line under its number, in small steps with Shift. Press
it for the next one, or tap one on the screen. If it changes the keyboard's lights
instead, hold it down for some seconds.

| Touch | |
| --- | --- |
| Tap the code | Place the cursor |
| Tap left of a part | Run it, then mute and unmute it |
| Drag the code up or down | Scroll |
| Drag a knob sideways | Change that value in the code, live if it is playing |
| Pull a line from a dim square at the right to a word | That knob turns it from now on. Every word that it can go to has corners |
| Tap a mistake | Take it away |
| Tap a lit square twice | Its knob lets go, and the value stays |
| Tap `run`, `mute`, `pause`, `stop` or `undo` | Same as the key under it |
| Tap `part`, `knobs`, `mixer`, `global` or `help` | What the panel under the code shows |
| Tap the arrow next to them | Hide the panel, so that there is room for more code, or bring it back |
| Tap a scene in the strip | It starts at the next bar |
| Tap `+` in the strip | A new scene, with the parts that play now |
| Tap a mark behind a part | The part goes into that scene or out of it. If the scene plays, from the next bar |
| Pull the name of a part onto a scene | It plays there too, with the lines it has in the scene that plays |
| Tap `sound of bass` | Opens that sound. Escape, or a tap on its name at the top, goes back to where you were |
| Hold a finger on a scene, the name of a part or a sound | What can be done with it: `copy`, `edit`, `sound`, `remove`, `tidy` |
| Slide `compress`, `low`, `mid` or `high` under `global` | Changes [everything together](../docs/language.md#everything-together), and writes it into the code |
| Tap a part under `global` | The others dip when it plays. Again: no more |
| Slide a fader up or down under `mixer` | How loud that part is, for the first sixteen parts. It writes `gain` into its code, or `gain * .8` under one that is a pattern. The number is in dB; with a `*` it is how much that factor changes |
| Tap `M` or `S` under a fader | Mutes that part, or plays it alone. Again: as before. It writes [`mute` or `solo`](../docs/language.md#mute-and-solo) into its code |
| Tap an example under `help` | It goes into the code, in place of a line with the same word, and is heard if the part plays |
| Tap `all words` under `help` | Everything there is, in groups |
| Slide `release` under `global` | How long the dip is |
| Tap the loudness under `global` | Puts out `TOO LOUD`, which stays lit until then |

The `sound` page shows a synth as a schematic. It opens the one at the cursor or
the one the part there plays. All changes go into the code right away.
The line at the top says whose sound it is. When several parts play it, a change is for
all of them, and `own copy` gives this part one for itself.

Parts that play samples or a synth of SuperDirt are there too, next to your own
sounds. Looking at them changes nothing. The first change writes the sound into
the code as a `synth` with the name of the part, which plays it from then on; one
undo takes that back. Plain `lpf`, `res`, `hpf`, `room` and `delay` lines of the
part move into it. Recordings of the synths before and after are within 0.1 dB of
each other, except `superhex`, which gets 3 dB louder, and those with chance in
them. Not possible yet: `superfm`, and parts with `n`, `loopat` or `unit`.

| Touch | |
| --- | --- |
| Tap a module | Show its knobs |
| Tap `+ module` | Add one; the synths of SuperDirt are behind the last one |
| Drag an orange module onto another one | It moves the main knob there; again to cut the wire |
| Drag an orange module onto a knob | It moves that knob |
| Drag a source onto an effect or `out` | Send it there |
| Drag an effect onto another | Take its place |
| Drag a knob sideways | Turn it; an orange `~env` is how much `env` moves the knob before it |
| Tap the left or right of a list or a whole number | One step |
| Tap the line above the knobs, if it says `1/2` | The next ones |
| Tap or slide along the keys at the bottom | Hear those notes |
| Tap `keys` | Put the keys away, or back. There is room for 8 knobs without them |
| Tap a name or `+ new` | Another sound, a new one |

`try` (Ctrl+E) plays one note, `remove` (Ctrl+D) takes the module away. The keys
light up with the notes of this sound, and move to where they are. Behind the curve
of a filter are the frequencies that are in the sound right now, up to 6 kHz, and a
dot runs along an envelope with every note. An orange module that moves nothing is
dark and says `NOT CONNECTED`. The page takes about 16% of one core while music
plays, of which the keys are 1.5%.

At the start a drop falls into the dark screen, and behind its rings a line sweeps
down and leaves the code behind. It takes 1.9 seconds.
Any key or touch skips it. Until the sound is ready, a panel in place of the
knobs draws waves, as far as SuperCollider has loaded going by how long it
took last time. Code run before that waits, counted as `queued`. The
waves jump with the first notes, then the knobs appear.

Notes light up in the code while they play: strong when they start, softer until
they end. The player tells the editor the place of each note along with the
moment it sounds.

Playing the house beat in `examples/` takes 0.34% of one core and leaves at least
90 ms to spare for every note (2026-12-24, `ui --play examples/house.slop 6`).

The code is saved by itself, about a second after a change, to the piece that is
open in `~/patterns` on the Pi. The first one is called `session`.

From the Mac: `./deploy.sh USER@HOST` in the repo root copies and builds
everything. Type on the Pi's screen from there with
`ssh -t USER@HOST 'tmux attach -t ui'` (leave with Ctrl+B, then D).

`screenshot.py` saves the screen as a PNG and `fake-touch.py` simulates a finger.

## The library

`library` in the top bar (Ctrl+L) has five kinds of things: beats, melodies, sounds,
samples (the scanner) and pieces (the files). It opens at the kind the cursor is on.

A tap on one plays it in the piece, in time, with the sound of the part. If nothing
plays yet, the piece starts. Nothing is decided until you take it, and until then
nothing is saved.

| Touch | Key | What it does |
|---|---|---|
| Tap one | Arrows | Hear it in the piece. Each choice starts from what was there before |
| Tap a part | | The one it is for. Without that, a part of the same kind, or a new one |
| Tap a step | | A hit more or less. For beats that fit in 16 steps |
| Tap the square left of a line | | Switch the line off, as a comment, or on |
| `fuller` `thinner` `another` `stranger` | F T A S | Rewrite the pattern |
| `take` | Enter | It is in the piece; undo brings back what was there |
| `back` | Escape | As it was before. Once more goes to the code |
| `keep` | Ctrl+K | Put the pattern or the sound of the part under `yours` |
| `edit` | E | Under `sounds`: opens the sound of the part with its modules |
| | Tab, Page Up and Down | The next kind, the next family |

Going to the code takes it as well. The chosen one of `yours` gets another name with one
more tap, and `remove` moves it to `library/removed`. What is in a piece never changes
with the library. Your own ones are text files:

```
patterns/library/beats/broken.slop
patterns/library/melodies/night.slop
patterns/library/sounds/acid 2.slop
```

In a beat, `x` is the sound of the part that plays it.

## The files

`pieces` in the library lists the pieces, the open one first. A piece is one page of code. A
take is a piece as it was at one moment: the code, where the knobs were, and which
parts played or were muted.

| Touch | What it does |
|---|---|
| Tap a piece or a take | Choose it; the parts it plays are at the bottom |
| `load` (Enter, or Ctrl+E) | Bring it in at the next bar |
| `keep` (Ctrl+S) | Keep the open piece as a new take |
| `undo` (Ctrl+Z) | Not after all; or once it is there, back to what was open before |
| `+ new` | A new piece with a kick, in the same tempo, at the next bar |
| Tap the name of the chosen piece | Type another one, then `done`. Another tap makes one up |
| `remove` at the bottom (Delete) | The chosen take, or a piece that isn't open with its takes, goes to the folder `removed`. `undo` brings the last one back |
| `copy to the stick` | With a USB stick in: all pieces, takes and your library go into a new folder on it, `slop2/` and the time |
| `bring back` | Adds what is in the newest copy and not here. Nothing is replaced: a piece that is different here comes as a take |

Wait for `You can pull it out` before you take the stick.

The arrow keys choose too, and Escape goes back to the code.

Before anything is loaded, what is there is kept as a take, unless there is one just
like it. If that can't be written, nothing is loaded. A take continues the count of
bars, another piece starts from its first bar. When the music is stopped or paused,
it is there at once and waits for `play`. A part with a mistake stays silent, the
others play.

Everything is a text file, so it can be copied or edited anywhere:

```
patterns/night shift.slop            a piece
patterns/takes/night shift/3.slop    its third take
patterns/.open                       which piece is open
```

Names have up to 20 letters, digits, spaces, `-` and `_`. Files with other names,
such as `session.before-menus.slop`, are left alone and not listed.

## The scanner

`samples` in the library shows a sample as a landscape: time runs from left to right, low
notes are in front, high notes at the back. A tap on the selected `sample` module
of the sound page opens it too.

| Touch | What it does |
|---|---|
| Drag the `samples` rows sideways | Go through the folders, or the samples of one, and hear them |
| `use it` / `add it` | Put the sample on the screen into the sound |
| A slice in the landscape | Play it and pick it for the steps |
| The orange ends of the waveform | Use only that piece of the sample |
| `cut into` | How many slices |
| One of the 16 steps | Play the picked slice there, or nothing |
| `+ new` | Add a part that plays this sample |

Under every name is how loud that sample is from start to end. A step lights up when
it plays and fades slowly.

Trying samples changes nothing in the code. The steps are a `slice` line in the
part, like `slice 8 0 3 ~ 5`, and take over its rhythm. Slices written by hand in
ways that 16 steps cannot show are left alone, and so are parts with `notes`,
`chords` or `rhythm`. The ends are `begin` and `end` of the `sample` module, and
the slices divide what is between them.
