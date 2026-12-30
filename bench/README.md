# Bench test (phase 1)

Finds out whether the stock software stack meets the
[targets](../docs/architecture.md#latency-and-boot-time-targets) before anything
custom is built.

## Setup

- Raspberry Pi 5, 2 GB (the architecture doc recommends 4 GB)
- Raspberry Pi OS Lite, 64-bit, stock kernel
- Waveshare WM8960 Hi-Fi Sound Card HAT with its small speakers
- Waveshare 10.1-DSI-TOUCH-A touchscreen on CAM/DISP 1, 5 V from the header on top of the HAT

## Run it

On a fresh Raspberry Pi OS Lite card, copy this folder to the Pi, then:

1. `sudo bash 01-system.sh` (reboots at the end)
2. `bash 03-superdirt.sh`
3. `sudo bash 04-wm8960.sh` for the WM8960 HAT (reboots at the end)
4. `bash wm8960-mixer.sh` to route the sound and set a safe volume
5. `sudo bash 05-autostart.sh` to start everything at power-on (shuts the Pi down at the end)
6. `sudo bash 06-display.sh 1` for the touchscreen (reboots at the end)
7. `./deploy.sh USER@HOST` on the Mac, then `sudo bash slop2/bench/07-ui.sh` on the Pi, to start the [UI](../ui/README.md) at power-on
8. `sudo bash slop2/bench/08-fast-start.sh try` on the Pi for a faster power-on, used for one start only; then the same with `keep` to make it permanent, or `undo`
9. `sudo bash slop2/bench/09-steady-memory.sh` on the Pi, against dropouts after updates and other big jobs, or the same with `undo`
10. `sudo bash slop2/bench/10-from-the-screen.sh` on the Pi, once, so that the instrument may turn itself off and use USB sticks

To play: `bash start-audio.sh hw:wm8960soundcard` (or no argument for no hardware), then
`../ui/ui --play FILE SECONDS`, or `bash start-all.sh` for everything. `bash stop.sh` stops everything.
`bench.py` records to a file and prints SuperCollider's CPU load.

## Results

The results up to 2026-12-23 are with Tidal in GHCi, which our own pattern engine
replaced on 2026-12-24. See git history for its scripts.

2026-12-23. Tidal 1.10.3, SuperDirt v1.7.4-18-ga3046d1, SuperCollider 3.13.0,
stock kernel, default CPU governor (ondemand).

| Metric | Target | Dummy driver | WM8960 HAT |
| --- | --- | --- | --- |
| Dropouts, dense pattern, 256 frames at 48 kHz | 0 in 1 hour | 1 in 30 s | **0 in 1 hour** |
| Dropouts while starting up | | 0 | 1 |
| OS boot | | 13.2 s | 14.1 s |
| Tidal ready | | 2.1 s (cached) | 2.7 s (first start after boot) |
| SuperDirt ready, all samples | | 5.3 s (cached) | 15.3 s (first start after boot) |
| RAM in use while playing | Under 60% of installed | 999 MB (50%) | 1035 MB (51%) |
| SuperCollider CPU, dense pattern | | 12.5% | 12.1% |

JACK used 3 periods on the HAT and reported 16 ms maximum output latency. The
dummy-driver run was missing `sc3-plugins-language`; the HAT run had it.

The 1-hour run ([log](results/2026-12-23-soak-wm8960.csv), made with `soak.sh`)
peaked at 12.3% SuperCollider CPU, 1028 MB of RAM and 48.8 °C, with no swap or
throttling. Nobody was typing or turning encoders, so repeat it once the UI and
control panel exist.

### Knobs, pause and stop

2026-12-26, own engine, WM8960 HAT. A long note is recorded while a simulated
finger throws a knob from end to end 36 times. The delay is from the finger to the
sound in the recording, whose clock JACK sets to the moment of output.

| | Middle | Worst |
| --- | --- | --- |
| At first | 41 ms | 43 ms |
| Without SuperDirt's limiters, which look 20 ms ahead | 23 ms | 26.5 ms |
| **With buffers of 128 frames instead of 256** | **9 ms** | **11 ms** |

A house beat with an extra tune ran for 5 minutes while three knobs were turned all the
time: no dropouts, 12% of a core for SuperCollider and 3% for the UI. Pausing, going on,
stopping and starting cause none either. The hour-long run comes with stage 5.

After a pause the beat goes on in its grid, and a stop leaves no echo. Neither
clicks.

### Startup

Power-on to sound: **about 19 s** (stopwatch, one cold start), against a target
of about 10-15 s. The log on the Pi splits it up:

| Stage | Time |
| --- | --- |
| Before Linux starts (stopwatch minus log) | about 5 s |
| Linux, until the sound HAT is ready | 4.6 s |
| Tidal and SuperDirt, until the notes play | 9.4 s |

Samples are now read the first time they are played. With the files cleared from
the disk cache (`evict-cache.py`), that and removing a fixed 2-second wait took
the stack from 15.3 s to 8.4 s. RAM after startup fell from 1042 MB to about
590 MB and grows as samples are used. The dropout results above are from before
this change, with every sample preloaded (`PRELOAD=1`).

Still to measure: the long run with samples loaded on demand and 128 frames.

## Dropouts after big jobs

Found on 2026-12-29. Linux tidies the memory in the background (`kcompactd`), and the
sound had to wait whenever a page it uses was moved. Each round below was a full build,
a fresh start and 20 seconds of music:

| | Pages moved while playing | Dropouts while playing |
| --- | --- | --- |
| Before | 2983, 4982 | 2, 3 |
| With the memory of SuperCollider locked | 8346, 1768 | 5, 1 |
| Also with `09-steady-memory.sh` | 0, 0, 0, 0 | **0, 0, 0, 0** |

Locking takes about 290 MB more. A single dropout while SuperCollider loads its synths
remains, before anything can be heard.

## Fast start (2026-12-23)

`08-fast-start.sh` puts the screen first. Seconds after Linux starts, from
`~/logs/startup.csv`:

| | First picture | Sound ready |
| --- | --- | --- |
| Normal start, before | about 5 | 14.8 |
| Normal start, editor started early | 4.2 to 5.1 | 14.8 to 15.8 |
| Fast start | 2.2 to 2.3 | 13.1 to 13.5 |

By stopwatch, until the editor appears: 10 to 11 s from plugging in with the
normal start, and about 4 s on a restart with the fast start and the new
bootloader settings. A cold start with the fast start is not timed yet.

What made the difference: no initramfs, screen drivers loaded before systemd
(`slop2-init`), no cloud-init, no kernel messages on the serial port, and no
network-install check or serial debug output in the bootloader.

### Sound (2026-12-23)

Seconds from `start-all.sh` until the sound is ready, with the files cleared
from the disk cache (`evict-cache.py`):

| | Sound ready |
| --- | --- |
| Before | 10.0 (2 starts) |
| Now | 5.6 (4 starts) |
| Files already in memory, before | 4.2 |

About 325 MB came from the card in small pieces, at a third of its 95 MB/s. Now:

- `ui --readahead` reads the files in one go. `make-readahead.sh` lists them;
  run it again after updating SuperCollider.
- SuperDirt's language side, JACK and the audio server start together.
- Only the samples used in the saved patterns are listed before the sound is
  ready. The rest follow, about 2 seconds later.

Tidal needed 4.3 seconds by itself, most of the wait. Without it a start with a
cold cache took 4.3 seconds (2026-12-24, 1 start), all of it SuperCollider. A real
power-on is not measured yet.

At a real power-on (one start) the sound was ready 9.4 seconds after Linux
started, down from 13.1 to 13.5, and 7.3 seconds after the first picture, down
from about 11. Tidal took 5.8 seconds, SuperDirt 7.1.
