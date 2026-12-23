# Bench test (phase 1)

Finds out whether the stock software stack meets the
[targets](../docs/architecture.md#latency-and-boot-time-targets) before anything
custom is built.

## Setup

- Raspberry Pi 5, 2 GB (the architecture doc recommends 4 GB)
- Raspberry Pi OS Lite, 64-bit, stock kernel
- Audio interface: none yet, HDMI only

## Run it

On a fresh Raspberry Pi OS Lite card, copy this folder to the Pi, then:

1. `sudo bash 01-system.sh` (reboots at the end)
2. `bash 02-tidal.sh`
3. `bash 03-superdirt.sh`

To play: `bash start-audio.sh hw:NAME` (or no argument for no hardware), then
`bash start-tidal.sh` and `tmux attach -t ghci`. `bash stop.sh` stops everything.
`bench.py` records to a file and prints SuperCollider's CPU load.

## Results

First run, 2026-12-23. Tidal 1.10.3, SuperDirt v1.7.4-18-ga3046d1,
SuperCollider 3.13.0, stock kernel. These used JACK's dummy driver, with no audio
hardware, so the dropout and latency targets are still open.

| Metric | Target | Measured |
| --- | --- | --- |
| Audio dropouts, 256 frames at 48 kHz | 0 in 1 hour | 1 in a 30-second dense pattern (dummy driver) |
| OS boot | | 13.2 s, of which 7.3 s is waiting for the network |
| Tidal ready | | 2.1 s, files already cached |
| SuperDirt ready, all samples | | 5.3 s, files already cached |
| Power-on to sound | About 10–15 s | Not measured |
| RAM in use while playing | Under 60% of installed | 999 MB of 2010 MB (50%), all samples loaded |
| SuperCollider CPU, dense pattern | | 12.5% average |

`sc3-plugins-language` was missing in this run, so some SuperDirt synths did not load.
