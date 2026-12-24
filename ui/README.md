# UI

A live-coding editor for the Pi's upright 800×1280 screen, in C++ without any
libraries. It draws a grid of 57 × 45 characters straight to the framebuffer in
Terminus (from the Pi's `console-setup` fonts) and reads the touchscreen
directly. `mockup.py` made the original design, `mockup-v1.png`.

| File | |
| --- | --- |
| `pattern.hpp` | Patterns: which notes there are in a span of time |
| `language.hpp` | Reads the [language](../docs/language.md) and makes patterns of it |
| `player.hpp` | Sends the notes to SuperDirt, 120 ms ahead of time, from its own thread |
| `main.cpp` | The screen, the keys and the touchscreen |
| `test.cpp` | Checks the first three, on a Mac too: `make test` |

A part is a name at the left edge with the lines indented under it. Bright is the
part you are in, amber is playing, dim is muted or not started.

| Keys | |
| --- | --- |
| Ctrl+E or Alt+Enter | Run the part |
| Ctrl+T | Mute or unmute it |
| Ctrl+K | Hush everything |
| Ctrl+Z | Undo |

| Touch | |
| --- | --- |
| Tap the code | Place the cursor |
| Tap left of a part | Run it, then mute and unmute it |
| Drag the code up or down | Scroll |
| Drag a knob sideways | Change that value in the code, live if it is playing |
| Tap `run`, `mute`, `hush` or `undo` | Same as the key next to it |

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
