# Bench test (phase 1)

Finds out whether the stock software stack meets the
[targets](../docs/architecture.md#latency-and-boot-time-targets) before anything
custom is built.

## Setup

- Raspberry Pi 5, 2 GB (the architecture doc recommends 4 GB)
- Raspberry Pi OS Lite, 64-bit, stock kernel
- Audio interface: none yet, HDMI only

## Results

| Metric | Target | Measured |
| --- | --- | --- |
| Audio dropouts, 256 frames at 48 kHz | 0 in 1 hour | |
| Power-on to sound | About 10–15 s | |
| Peak RAM, default samples loaded | Under 60% of installed | |
