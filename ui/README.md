# UI

A Tidal editor for the Pi's upright 800×1280 screen: one C++ file, no libraries.
It draws a grid of 57 × 45 characters straight to the framebuffer in Terminus
(from the Pi's `console-setup` fonts), runs Tidal in GHCi, and reads the
touchscreen directly. `mockup.py` made the original design, `mockup-v1.png`.

A pattern is a block of lines with no empty line inside. Bright is the block you
are in, amber is playing, dim is muted or not started.

| Keys | |
| --- | --- |
| Ctrl+E or Alt+Enter | Run the block |
| Ctrl+T | Mute or unmute it |
| Ctrl+K | Hush everything |
| Ctrl+Z | Undo |
| Ctrl+C | Interrupt code that does not finish |
| Ctrl+R | Restart Tidal |

| Touch | |
| --- | --- |
| Tap the code | Place the cursor |
| Tap left of a block | Run it, then mute and unmute it |
| Drag the code up or down | Scroll |
| Drag a knob sideways | Change that value in the code, live if it is playing |
| Tap `run`, `mute`, `hush` or `undo` | Same as the key next to it |

At the start a line sweeps down and leaves the code behind, in under a second.
Any key or touch skips it. Until the sound is ready, a panel in place of the
knobs draws waves, as far as Tidal and SuperCollider have loaded going by how
long it took last time. Code run before that waits, counted as `queued`. The
waves jump with the first notes, then the knobs appear.

Notes light up in the code while they play: strong when they start, softer until
they end. Tidal sends the place of each note over UDP port 57121, from the
second target in `bench/BootTidal.hs`. Only text in quotes can light up, and
only in patterns `d1` to `d16`. The light is within about 5 ms of the sound
(2026-12-23, kick only, measured against the synth starts in scsynth) and costs
about 1% of one core.

The code is saved by itself to `~/patterns/session.tidal` on the Pi.

From the Mac: `./deploy.sh USER@HOST` in the repo root copies and builds
everything. Type on the Pi's screen from there with
`ssh -t USER@HOST 'tmux attach -t ui'` (leave with Ctrl+B, then D).

`screenshot.py` saves the screen as a PNG and `fake-touch.py` simulates a finger.
