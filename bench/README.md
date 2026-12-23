# Bench test (phase 1)

Finds out whether the stock software stack meets the
[targets](../docs/architecture.md#latency-and-boot-time-targets) before anything
custom is built.

## Setup

- Raspberry Pi 5, 2 GB (the architecture doc recommends 4 GB)
- Raspberry Pi OS Lite, 64-bit, stock kernel
- Waveshare WM8960 Hi-Fi Sound Card HAT with its small speakers

## Run it

On a fresh Raspberry Pi OS Lite card, copy this folder to the Pi, then:

1. `sudo bash 01-system.sh` (reboots at the end)
2. `bash 02-tidal.sh`
3. `bash 03-superdirt.sh`
4. `sudo bash 04-wm8960.sh` for the WM8960 HAT (reboots at the end)
5. `bash wm8960-mixer.sh` to route the sound and set a safe volume

To play: `bash start-audio.sh hw:wm8960soundcard` (or no argument for no hardware), then
`bash start-tidal.sh` and `tmux attach -t ghci`. `bash stop.sh` stops everything.
`bench.py` records to a file and prints SuperCollider's CPU load.

## Results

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

Still to measure: power-on to sound, encoder latency.
