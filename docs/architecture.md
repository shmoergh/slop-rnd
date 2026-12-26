# Live-coding instrument: architecture v0

2026-12-21 · Gábor Hoffer

The first design. Where it differs from [the spec](spec.md), the spec wins.

## Goal and principles

Build an open-hardware live-coding instrument: a Raspberry Pi 5 with its own music language, with a screen, a keyboard, transport keys and rotary encoders, that boots straight into a custom UI. A commercial version on a Compute Module 5 is a possible later step.

- **Our own language and pattern engine.** Easier to write than Tidal or Strudel, whose ideas it builds on, and loaded in an instant. It sends OSC to SuperCollider and SuperDirt. This replaced Haskell Tidal in GHCi on 2026-12-24.
- **Stability over minimum latency.** The player schedules events ahead of time, so the goal is zero audio dropouts at a ~5 ms buffer, not the smallest buffer possible.
- **Close to the metal where it pays off.** No desktop, no browser: a minimal Linux image, a real-time kernel, a UI drawn straight to the display. No bare-metal rewrite unless measurements demand it.
- **Pull-the-plug safe.** Read-only system partition; user data on a separate partition.
- **Open by default.** Hardware, firmware and image build are all published, which also meets the GPL requirements of SuperCollider and SuperDirt.

## System architecture

```mermaid
flowchart LR
  screen["Screen + keyboard"]
  panel["Control panel<br/>RP2040, encoders, keys"]:::own
  subgraph pi["Raspberry Pi 5 · Buildroot Linux, RT kernel"]
    ui["UI shell<br/>editor, eval, parameter pages"]:::own
    bridge["Control bridge<br/>USB MIDI in, OSC out"]:::own
    engine["Language and<br/>pattern engine"]
    sd["SuperCollider + SuperDirt<br/>synths and sampler"]
    jack["JACK / ALSA<br/>48 kHz"]
  end
  audio["Audio interface<br/>USB now, I2S codec later"]
  screen <--> ui
  panel --> bridge
  ui <-->|code in, errors out| engine
  bridge -->|transport keys| ui
  bridge -->|OSC params| sd
  engine -->|OSC events| sd
  sd --> jack --> audio
  classDef own stroke:#2a78d6,stroke-width:2px
```

Blue outlines mark what this project builds.

Two paths meet at SuperDirt. Typed code goes through the pattern engine, which schedules events ahead of time. Encoder moves skip it and reach the sound engine directly, so the knobs respond immediately.

## Software stack

Every layer is off-the-shelf except the UI shell, the control bridge and the control-panel firmware, which are this project's own code.

| Layer | Choice | Notes |
| --- | --- | --- |
| OS image | Buildroot (prototype: Raspberry Pi OS Lite) | Read-only root, writable `/data`, A/B slots |
| Kernel | Mainline with PREEMPT_RT | Performance governor; one core isolated for audio |
| Updates | RAUC or SWUpdate | A/B with automatic rollback |
| Audio server | JACK (or plain ALSA) | 48 kHz, 128-frame buffer |
| Sound engine | SuperCollider (scsynth) + SuperDirt | Synths and sampler; samples on `/data` |
| Pattern engine | Own code, C++, part of the UI program | Sends OSC to SuperDirt; see [the language](language.md) |
| UI shell | Own code: C++ or Rust, SDL2 or LVGL on KMS/DRM | Code editor, eval feedback, parameter pages, scope |
| Control bridge | Own code: daemon mapping USB MIDI to OSC | Encoders to SuperDirt params; transport to the pattern engine |
| Control firmware | Own code: RP2040 firmware | Scans encoders and keys; USB MIDI class device |

**Sounds of our own:** the UI sends the modules and wires of a sound to `bench/synths.scd`, which builds a SuperCollider synth of them in about 30 ms. Knobs travel with every note, so turning one builds nothing.

**How the UI plays:** the language and the pattern engine are part of the UI program. The player runs in its own thread, so drawing never delays a note.

**Knobs, pause and stop** have a direct way to SuperCollider. [What the sound engine is told](engine.md) lists every message.

**Boot order:** the UI and SuperCollider start in parallel. The editor accepts typing before the sound is ready and plays once it is.

## Hardware: prototype vs product

Prototype on a standard Pi 5 with off-the-shelf parts. Build the product as a custom carrier board around a Compute Module 5.

| Part | Prototype | Product |
| --- | --- | --- |
| Compute | Raspberry Pi 5, 4 GB | CM5 with eMMC; RAM size chosen from measurements |
| Storage | microSD (A2 class) | On-module eMMC |
| Audio | USB audio interface or I2S DAC HAT | I2S codec on the carrier board |
| Display | Waveshare 10.1-DSI-TOUCH-A, 800×1280, used upright (portrait) | DSI panel in the enclosure |
| Keyboard | Any USB keyboard | Compact built-in or detachable keyboard (open question) |
| Controls | RP2040 board, encoders, keys on perfboard | RP2040 and controls on the carrier board or a front-panel PCB |
| MIDI | USB MIDI from the Pi | Add TRS MIDI in/out on the carrier |
| Power | Official 27 W USB-C supply | USB-C PD input on the carrier |

**Why the RP2040:** it scans and debounces the controls and presents them as a USB MIDI device. The Pi's real-time cores stay free, and the panel also works as a controller on a laptop running Tidal or Strudel.

**Why external audio:** the Pi 5 dropped the 3.5 mm jack, and HDMI audio is no use on stage. External or on-board audio is required in every version.

## Prototype parts list

The prototype bench costs roughly €240–440. Prices are approximate, from memory rather than looked up; check current prices before ordering.

| Part | Example | Qty | Approx. € each |
| --- | --- | --- | --- |
| Raspberry Pi 5, 4 GB | Official board | 1 | 60–80 |
| Active cooler | Official Pi 5 active cooler | 1 | 5–8 |
| Power supply | Official 27 W USB-C | 1 | 12–15 |
| microSD card, 64 GB, A2 | Any reputable brand | 2 | 10–15 |
| Audio interface | Class-compliant USB interface, or an I2S DAC HAT (HiFiBerry-style) | 1 | 30–100 |
| Display | 7" DSI touch display or a small HDMI panel | 1 | 50–90 |
| Keyboard | Compact USB mechanical keyboard | 1 | 30–60 |
| Microcontroller | Raspberry Pi Pico (RP2040) | 1 | 5 |
| Rotary encoders with push switch | EC11-type, detented | 8 | 1–2 |
| Encoder knobs | Knurled caps to fit the shafts | 8 | 0.5–1 |
| Transport keys | Mechanical key switches with caps (play, stop, eval, hush, shift, pages) | 6–8 | 1 |
| Perfboard, headers, wire | Prototyping kit | 1 | 10–15 |
| Headphones or monitors | What you already own | 1 | — |

The second microSD card holds a known-good image, so a broken experiment never blocks work.

## Latency and boot-time targets

These are working targets, not measurements: phase 1 measures them, and they are revised from the results.

| Metric | Target | How |
| --- | --- | --- |
| Audio buffer | 256 frames at 48 kHz (~5.3 ms) | RT kernel, isolated audio core, JACK |
| Audio dropouts | 0 in a 1-hour stress pattern | Run a dense pattern while turning encoders and typing |
| Encoder to sound | Under 10 ms | RP2040 USB MIDI, then OSC straight to SuperDirt |
| Power-on to UI | Under 5 s (Buildroot) | Minimal init, no desktop, UI as the first service |
| Power-on to sound | About 10–15 s | SuperCollider loads in the background; the editor is usable before it finishes |
| Peak RAM | Under 60% of installed | Measured with the full default sample set loaded |

SuperCollider's own start is what is left of the wait.

## Risks and open questions

The biggest risk is the UI effort, not the hardware: a good code editor drawn without a browser is the bulk of the project's own code.

| Risk | Impact | Mitigation |
| --- | --- | --- |
| UI shell scope (editor, highlighting, errors, visuals) | Months of work; it defines the product | Start with a plain editor and eval; add visuals later; consider embedding an existing editor component |
| RAM headroom on smaller models | Swapping causes audio dropouts | Measure in phase 1; ship a smaller default sample set; 4 GB minimum for the prototype |
| Sample licensing | Default SuperDirt samples have mixed licences and cannot ship in a product | Build or commission a CC0 sample pack |
| Naming and community | The ideas come from Tidal and Strudel, which are community projects | Credit them; no "Tidal" or "Strudel" in the product name |
| Certification (CE, FCC, UKCA) | Cost and time before any sale | CM5 module helps; budget testing for the carrier board |
| Pi supply and pricing | BOM cost swings | Design for CM5; keep the RAM size flexible |

**Open questions**

- [ ] Built-in keyboard, or bring-your-own USB keyboard?
- [ ] How many encoders, and what do their pages control by default?
- [x] Display size and aspect: 10.1" touchscreen, used upright at 800×1280 (decided 2026-12-23).
- [ ] Audio inputs (live sampling, effects on external sound), or outputs only?
- [ ] Which open-hardware licence: CERN-OHL-S or another?
- [ ] Project name.

## Roadmap

Measure first; swap engines only if the numbers demand it.

1. **Bench test:** Pi OS Lite, Tidal, SuperDirt, USB audio, no changes. *Gate: RAM, dropouts and boot time measured.*
2. **UI shell:** editor and eval on KMS, talking to GHCi. *Gate: a full jam with no desktop running.*
3. **Control panel:** RP2040 firmware, encoders, transport keys. *Gate: encoder to sound under 10 ms, no dropouts.*
4. **Buildroot image:** read-only root, A/B updates, boots into the UI. *Gate: survives repeated power pulls, boot targets met.*
5. **CM5 carrier board:** on-board I2S audio, MIDI, front panel, enclosure. *Gate: pre-compliance test passed.*
6. **Optional engine swaps:** only where measurements show a real problem.

Phase 1 is a weekend of work and decides the RAM size and whether the targets above are realistic. Control-panel work can start during phase 2, but its gate is checked after the UI shell's.
