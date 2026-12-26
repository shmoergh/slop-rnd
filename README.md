# slop2

An open-hardware live-coding instrument: a Raspberry Pi 5 with its own
music language and pattern engine, playing through SuperCollider and SuperDirt,
with a screen, a keyboard, transport keys and rotary encoders. It boots straight
into its own UI.

**Status:** phase 2, the UI. It plays patterns written in its own language on a
2 GB Pi 5. Its sounds can be built from
modules and wires on the screen. Samples have
a view of their own, the Scanner: see them as a landscape, try them, cut them and
play the pieces in steps.

- [Spec](docs/spec.md): what it should become (draft)
- [Plan](docs/plan.md): in which order it gets built (draft)
- [Architecture](docs/architecture.md): design, parts list, targets, risks and roadmap
- [Language](docs/language.md): how to write music on it
- [UI](ui/README.md): the editor on the screen
- [Sound engine](docs/engine.md): every message it gets
- [Bench test](bench/README.md): the test setup and its results

## Licence

The software is under the [GNU GPL](LICENSE), version 3 or any later one. So you can
use, change and share it, and what you build from it stays open too. SuperCollider
(GPL 3) and SuperDirt (GPL 2 or later) are programs of their own that this one
talks to. Their samples are not part of this repo.
