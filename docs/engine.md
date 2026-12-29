# What the sound engine is told

slop2 talks to SuperCollider only through the messages below, all of them OSC over
UDP on the same machine. Whatever understands them can take SuperCollider's
place. `ui/player.hpp` and `ui/meters.hpp` send them; `bench/synths.scd`,
`bench/transport.scd`, `bench/dynamics.scd` and `bench/meters.scd` are the other side.

## To the language side, port 57120

| Address | Values | |
| --- | --- | --- |
| `/dirt/play` | Names and values in pairs | One note. In a bundle with the exact moment to play it, about 120 ms ahead |
| `/slop2/synth` | Name, then its modules and wires | Builds a sound. Sent only when those change. Its name is `z_NAME`, or `y_NAME` for the version of a piece that comes in while the other one still plays |
| `/slop2/pause` | None, in a bundle with the moment | Forget the notes to come and freeze those that sound, echoes included |
| `/slop2/go` | None, in a bundle with the moment | Go on from there |
| `/slop2/stop` | None | Silence at once |

**A note** always has `cps` (bars a second), `cycle` (the bar it starts in),
`delta` (its length in seconds), `orbit` (which of 12 channels) and `s` (the sound).
The rest are the [settings](language.md#settings) under SuperDirt's names, such as
`cutoff` for `lpf`. The dials of our own sounds are `zz_MODULE_DIAL`, from 0 to 1.

**A value can be a bus.** `c16003` in place of a number means: read control bus
16003 for as long as the note lasts. That is how a knob moves notes that already
sound.

**A sound** is a flat list of words and numbers, made by `Patch::description()`:

| Words | |
| --- | --- |
| `module` kind id into | A module, and the effect it goes to |
| `choice` name value | A setting that is a word, such as the shape of an `lfo` |
| `dial` name argument low high curve | A dial. Curve 0 is even, 1 goes by ratio, 2 has whole numbers |
| `follow` id argument | The dial before follows this mover, by that much |
| `end` | The end |

**A pause is exact.** The player remembers which notes the engine is about to
forget and sends them again when it goes on, so each one plays once.

**The last channel is never frozen**, so sounds can be tried in a pause.

## To the audio server, port 57110

| Address | Values | |
| --- | --- | --- |
| `/c_set` | Bus and value in pairs | Where the knobs are. Sent when one is turned, and all of them once a second |
| `/status` | None | Asks for the load, once a second |
| `/c_getn` | 15600, 16 | Asks how loud every channel is, how far the wave below has been written, how loud everything is before the limiter, how many dB `global` takes away, and how far the parts dip |
| `/c_setn` | 15640, 6 values | `global`: compress, attack, release, low, mid, high |
| `/n_run` | 999, 0 or 1 | Whether `global` does anything at all |
| `/b_getn` | 262143, 0, 512 | Asks for the wave: the last 43 ms, as 512 points |
| `/c_setn` | 15620, 13 values | How much of each of the 12 channels, and of everything together, is in that wave |

The levels and the wave are only for the screen. It asks for them 25 times a second
while there is something to see, and 4 times a second otherwise. `slop2Meters`
measures them, which takes about 1.5% of one core.

Knobs are set on buses 15700 to 15955. `slop2Knobs` smooths them over 12 ms and
puts them on 16000 to 16255, where the notes read them.

A bus holds the value itself, how far a dial is turned from 0 to 1, or a volume
as SuperDirt's `amp`, because its `gain` can't move during a note.

## Compressor and sidechain

A note can have `compress`, `compattack`, `comprelease` and `sidechain`, or `sidekey` and
`siderelease` when its part leads. Every channel has two effects for these, which sleep
until a note asks for them. `sidekey` is another number at
every note, which starts a dip `siderelease` seconds long. It is written on bus 15615, and the others turn themselves down by it. That is all they share.

`slop2Global` is node 999: the equalizer and the compressor for everything. It rests
unless the code asks for it.

## Before the speakers

`slop2Master` is the last step. It measures how loud everything is, before anything is
held back. It fades the few milliseconds around a pause or a
stop, so that they don't click, and keeps the sum of everything below the limit.
SuperDirt's own limiters, one on every channel, are off: they delayed all sound by
20 ms and did nothing for the sum.

## Back from it

| | |
| --- | --- |
| `/status.reply` | The load and the sample rate, for the top of the screen |
| `/tmp/superdirt-ready` | A file that says the sound is up |
