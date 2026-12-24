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
| `player.hpp` | Sends the notes to SuperDirt, 120 ms ahead of time, from its own thread |
| `main.cpp` | The screen, the keys and the touchscreen |
| `test.cpp` | Checks the language, the synths and the player, on a Mac too: `make test` |

A part is a name at the left edge with the lines indented under it. Bright is the
part you are in, amber is playing, dim is muted or not started.

| Keys | |
| --- | --- |
| Ctrl+E or Alt+Enter | Run the part |
| Ctrl+T | Mute or unmute it |
| Ctrl+K | Hush everything |
| Ctrl+Z | Undo |
| Ctrl+O | Go to the sound page and back |
| Ctrl+N | Go to the scanner and back |

| Touch | |
| --- | --- |
| Tap the code | Place the cursor |
| Tap left of a part | Run it, then mute and unmute it |
| Drag the code up or down | Scroll |
| Drag a knob sideways | Change that value in the code, live if it is playing |
| Tap `run`, `mute`, `hush` or `undo` | Same as the key next to it |

The `sound` page shows a synth as a schematic. It opens the one at the cursor or
the one the part there plays. All changes go into the code right away.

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
| Tap the line above more than 8 knobs | The next ones |
| Tap a name or `+ new` | Another sound, a new one |

`play` (Ctrl+E) plays one note, `remove` (Ctrl+D) takes the module away. The page
takes about 5% of one core while music plays, 8% while turning knobs.

At the start a line sweeps down and leaves the code behind, in under a second.
Any key or touch skips it. Until the sound is ready, a panel in place of the
knobs draws waves, as far as SuperCollider has loaded going by how long it
took last time. Code run before that waits, counted as `queued`. The
waves jump with the first notes, then the knobs appear.

Notes light up in the code while they play: strong when they start, softer until
they end. The player tells the editor the place of each note along with the
moment it sounds.

Playing the house beat in `examples/` takes 0.34% of one core and leaves at least
90 ms to spare for every note (2026-12-24, `ui --play examples/house.slop 6`).

The code is saved by itself to `~/patterns/session.slop` on the Pi.

From the Mac: `./deploy.sh USER@HOST` in the repo root copies and builds
everything. Type on the Pi's screen from there with
`ssh -t USER@HOST 'tmux attach -t ui'` (leave with Ctrl+B, then D).

`screenshot.py` saves the screen as a PNG and `fake-touch.py` simulates a finger.

## The scanner

The `scan` tab shows a sample as a landscape: time runs from left to right, low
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

Trying samples changes nothing in the code. The steps are a `slice` line in the
part, like `slice 8 0 3 ~ 5`, and take over its rhythm. Slices written by hand in
ways that 16 steps cannot show are left alone, and so are parts with `notes`,
`chords` or `rhythm`. The ends are `begin` and `end` of the `sample` module, and
the slices divide what is between them.
