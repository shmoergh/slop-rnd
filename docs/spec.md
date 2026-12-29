# Spec

Draft 1, 2026-12-26. From an interview with Gábor. Where this and
[the architecture](architecture.md) differ, this wins. The
[plan](plan.md) says in which order it gets built.

Marks: **[film]** is needed for the first milestone, **[1.0]** for the first
version others can build and extend, **[later]** is nice to have. *Proposed*
means it was not answered in the interview and is a suggestion.

## 1. What it is

A live-coding instrument you can hold: a flat deck with an upright screen, real
keys and real knobs. You write music as plain words, see it as wires and
landscapes, and change it by hand while it plays. It looks like a prop from a
science-fiction film and works like a serious instrument. Hardware and software
are open, and people can extend it.

**For whom.** Everyone finds their own way in, but when two needs collide, the
one who wins is the person who **can code and is new to music**.

**Where.** Mostly in a studio. It has to hold up on a stage.

**The first impression** is the object, then the living screen.

**It has failed if it never gets finished.** So whatever isn't marked [film]
waits until the film exists.

### Rules that settle arguments

1. The music never stops because of a mistake.
2. Everything is code. Whatever you do by touch or knob can be read as text.
3. Everything on the screen that moves, moves because of the sound.
4. It works fully without a network.
5. Plain words where it matters, science fiction in the details.
6. One thing you can hold or play at the end of every stage.

### Not part of it

Swappable hardware slots, a timeline, sales or payments, accounts, local AI, a
desktop or browser version. The last one stays possible: the language and the
pattern engine must not depend on the Pi, the screen or SuperCollider.

## 2. The first milestones

**First the software,** complete enough to make music with, on what is on the desk
now: the Pi, its touchscreen, headphones, and an ordinary keyboard or the Mac.
Nothing is ordered or built for a deck before that.

**Then the deck, and a film of it** being played. All of this is real, nothing is
staged:

- Music is written live, and the screen moves with it.
- A sound is built from modules, and knobs assigned in the code turn it.
- One key press goes from one scene to the next.
- Someone new switches it on and is led to their first beat.

In this spec, [film] on software means: part of that first complete software.

## 3. Keys, knobs and the deck

### Typing: every sign where people expect it

- **Any ordinary keyboard works.**
- **The deck's own keyboard is a straight grid** (ortholinear), for the look. Its signs
  stay in their standard places: `*` on Shift+8, the brackets right of P.
- The layout can be chosen, so that keyboards of other countries work too.
- Help with signs comes from the software: an opening bracket brings its closing one
  along, and with something selected it goes around it.
- Shortcuts follow what live coders and editors already use, where that exists.

### Playing: actions on ordinary keys **[film]**

The actions are what counts. Today they sit on an ordinary keyboard and on the
screen; a deck can give them keys of their own later. *The keys are proposed.*

| Action | Key | |
| --- | --- | --- |
| Run | Ctrl+Enter | The part at the cursor, as it is written now |
| Play / pause | Ctrl+Space | Time stands still, and goes on from the same place |
| Stop | Ctrl+. | Silence at once, back to bar 1 |
| Back to safety | Ctrl+Shift+. | The last state that played 8 bars without an error |
| Mute | Ctrl+M | The part at the cursor |
| Undo, redo | Ctrl+Z, Ctrl+Shift+Z | |
| Copy | Ctrl+D | The part, sound or scene at the cursor |
| Help | F1 | The card for the word at the cursor |
| Yours to program | F2 to F12 | In the piece, see below |

```
key 2 scene drop
key 3 mute bass
key 4 tap tempo
key 5 hold
  stutter 8
```

- `key 2` is F2, and a button on the screen. `hold` lasts as long as the key is down.
- Keys you haven't programmed start the scenes, in the order they are written.
- The programmed keys are part of the piece, so they are saved and shared with it.

### Turning: knobs without a deck

A `knob` in the code is drawn on the screen and turned by touch. A knob of any USB
MIDI controller can take its place. Real knobs on the deck do the same later, so
no piece has to change. They are connected to the Pi or a Pico, never to the keyboard,
which is only a keyboard. The volume knob of the Jedel KL81 stands in for them in
tests, and that goes away again.

### The deck, after the software

Known from the interview, and settled in detail only when its turn comes:

- One flat slab with the 10.1" upright screen on top and the keys below.
- A straight-grid keyboard with standard sign places. That takes 14 or 15 keys in a
  row instead of the 12 drawn before, so the deck gets about 31 cm wide, not 27.
- Knobs you assign in code, and a few extra keys for actions.
- Raspberry Pi 5, later a Compute Module 5 for the kit and the product.
- Headphones are a must. MIDI in and out, a projector output, balanced sound, audio
  in and an optional battery are wanted, roughly in that order.
- No slots for modules. USB gear works, and the case can be opened and changed.
- First published files to build it from, then a kit, then a finished product.

## 4. The language

Plain words, one per line, and indentation. [What exists](language.md) stays.
The words below are new; the exact spelling is settled when each is built.

### Knobs **[film]**

A knob is one more thing that can move a value, like `sine` or `drift`:

```
bass
  notes 0 ~ 0 3
  lpf knob 1 200 to 4000
```

- It works in parts and in the modules of a sound. One knob can move several values.
- The screen shows what each knob does and where it is.
- Four real knobs sit at the right of the screen, each next to a square with its
  number. A free one is connected by pulling a line from its square to any setting
  in the code. A lit square is in use, and tapping it twice takes the knob off.
- Turning one is heard on notes that are already sounding. Notes are sent 120 ms
  ahead today, so knobs need a way of their own to the sound engine.
- Where a knob was left is saved in the piece: `lpf knob 1 200 to 4000 at 900`.
- A knob without a job does nothing. *Proposed.*

### Scenes *Exists*

```
scene intro
  hats
  stabs
    lpf 400

scene drop
  kick
  hats
  bass
  stabs
```

- A scene names the parts that play. Lines under a part apply only in that scene.
- Parts exist once. Improving the bass improves it in every scene.
- A scene starts at the next bar. Until then the screen shows that it's coming.
- The keys F2 to F12 start them, unless you gave those another job.
- Without scenes, a piece is one living page, as it is now.

### Real code **[1.0]**

For those who want to go deep, without making the simple things harder:

```
set home a1

word stutter times
  chop times
  drop .2

bass
  notes 0 ~ 0 3
  root home
  when bar % 8 is 7
    stutter 8
```

Names for values, own words with inputs, and conditions. An own word works like a
built-in one, has its own help, and can be shared. Loops that never end can't be
written, so a word can't freeze the instrument.

### Mistakes

- A part with an error keeps playing its last working version. *Exists.*
- The message floats at the word, says what is wrong in plain words, and suggests
  a fix where there is one. *Exists.*
- Everything can be undone, by touch and knob too. *Exists for touch.*

## 5. Sound

- **SuperCollider makes the sound,** behind a clear line: the rest of the
  instrument only knows a short written list of messages (play this, build this
  sound, turn this knob, stop). Nothing in a saved piece may depend on
  SuperCollider, so the engine can be replaced one day.
- **Its own synths come first.** Drums, basses, pads and keys are built from its
  own modules, so every one can be opened and changed. **[film]**
- **A sample set comes with it:** drums, breaks, percussion, a few instruments and
  textures. Only CC0, so anyone may use the sounds in their music, change them and
  pass them on, also in a product, without naming anyone. "Royalty-free" isn't
  enough: such packs often forbid passing them on. A list with the source and
  licence of every file is part of the repo. **[film]**
- **SuperDirt's samples don't ship,** and aren't heard in the film: their rights
  are mixed and partly unclear. SuperDirt itself stays for now, its synths too.
- **Best at** dance music, ambient, and songs with melodies. That asks for a
  volume dip that follows the kick, a limiter at the end so it is loud without
  distorting, long evolving effects, and good chords. The first two are **[film]**.
- **Listening ahead** in headphones before the audience hears it. **[later]**

## 6. The screen

- **Tabs:** `code` and `library` (beats, melodies, sounds, samples, pieces). The sound
  page, with modules and wires, opens from the code. *Exists.*
- **Look:** one colour on black, one fixed-width font, thin lines.
- **Colour:** one base colour and one signal colour. Amber with orange is the
  standard. The signal colour is only for warnings and for things that move other
  things. Other base colours to choose from **[1.0]**, full themes **[later]**.
- **Details that hint at a world:** the start-up sequence, status readouts, the
  way things appear, small secrets. Never in error messages or help. **[film]**
  The world itself as a theme that people can swap or write **[later]**.
- **Projector:** first the same picture, big **[1.0]**. Then a view made for the
  audience **[later]**. Pictures you code yourself, perhaps **[later]**.

## 7. Learning

**The first mission [film].** On the first start, the deck speaks up and leads you
to a beat of your own in about ten minutes: a kick, a second part, a bass, a real
knob on its filter, one new wire, two scenes.

- It looks at what the music does, not at what was typed. Four kicks a bar count,
  however you wrote them.
- You can wander off, and it picks up where you are. You can skip it, and start
  it again.
- The result is a normal piece that is yours.

**Every word explains itself.** With the cursor on a word, one key opens a card:
what it does, what you'd hear, and an example that plays inside your piece and
can be kept or thrown away. For the words in the first mission **[film]**, for
all words **[1.0]**. Cards explain music and never assume theory.

**More missions [1.0]:** each about one idea, such as swing, chords or slicing.
They are plain files, so others can write them.

## 8. Pieces

- A piece is saved all the time. *Exists.*
- Several pieces, with names, and takes of each: how it was at one moment, with the
  knobs and what was muted. Loading happens at the next bar and never loses what was
  there. *Exists.* Deleting them on the screen **[1.0]**.
- **Sharing [1.0]:** one file with the code, the sounds, and the samples it uses.
  It opens on any other deck, by USB stick or download.
- Recording audio was not chosen. **[later]**

## 9. Extending it **[1.0]**

| What | Written in | Can break a show? |
| --- | --- | --- |
| Sounds and samples | The language, plus WAV files | Hardly |
| Words | The language | Hardly |
| Missions | Text and the language | No |
| Sound modules | SuperCollider | Yes |
| Screens and apps | Lua, with a small set of drawing and music functions (*proposed*) | Yes |

- An extension is a folder with a small text file: name, author, licence, version,
  what it adds, and which version of the instrument it needs.
- **The library is a public list on GitHub.** You add to it with a pull request.
  Each entry points to one exact version with a checksum. The deck browses the
  list when online and keeps what it installed. From a USB stick it works offline.
- **Checked, then trusted.** An installed extension may do anything the instrument
  can. So the check has to be good:
  - Automatic: it loads, it makes sound, it stays under a set processor load, it
    doesn't touch files or the network without saying so, its licence is stated.
  - By a person: the code is read before it is accepted, updates included.
  - It doesn't make this safe, only safer. The deck says so when installing.
- **Safe start.** Holding a key while starting switches all extensions off.
  Extensions are never updated by themselves.

## 10. Online

Only two things for 1.0: the library, and updates of the deck. An update is never
installed by itself, and the previous version can be brought back.

## 11. The ship's computer **[later]**

You ask in plain words, and it answers with a small change to your code.

- You see the change, hear it, and keep it or not. It never acts by itself.
- It can also explain a part or answer a question, building on the word cards.
- It uses an online service with your own key. Without a key or a network it is
  simply not there, and nothing else is missing.
- It is sent only the piece you are working on and your question, and says so once.

## 12. How good it has to be

| | Target | Now |
| --- | --- | --- |
| Dropouts in an hour of dense playing | 0 | 0 in 1 hour, on 23 December, before the new engine |
| Turning a knob until you hear it | Under 20 ms, also on sounding notes | 9 ms, at worst 11 ([measured](../bench/README.md#knobs-pause-and-stop)) |
| Power on to a picture | Under 10 s | About 4 s after a restart; not timed from cold |
| Power on to sound | Under 20 s | 9.4 s after Linux starts; not timed from cold since |
| Memory while playing | Under 60% of 2 GB | 51%, before the new engine |
| Pulling the plug | Never loses more than 5 seconds of work, always starts again | Not tested |

## 13. Licences and name

- **Software:** GPL 3 or later. **Hardware:** CERN-OHL-S 2. Both let anyone build,
  change and sell it, and ask them to publish their changes. **Texts:** CC BY-SA 4.
  **Own sounds:** CC0, so that music made with them is free of conditions.
- **The name** is yours alone. Others may sell decks, but not under it.
- The software licence fits those of SuperCollider (GPL 3) and SuperDirt (GPL 2 or
  later). *To check before publishing:* that the name is free.
- "slop2" is the working name. The real one is chosen before the film.
- The software has its licence since stage 1. The others come with their parts.

## 14. What happens to the prototype

You asked to question everything. This is the result.

| Part | Verdict | Why |
| --- | --- | --- |
| Own language | Keep, extend | Is what you described: plain words. Needs knobs, scenes, later real code |
| Own pattern engine | Keep | Works, tested, and not tied to the Pi. Pauses exactly since stage 1 |
| Sound page | Keep | It is the "two views, one truth" you chose |
| Scanner | Keep, polish later | Not needed for the film |
| Amber text screen | Keep | It is the look |
| SuperCollider | Keep, behind a clear line | Your choice. [The messages](engine.md) are written down |
| SuperDirt's samples | Replace | Rights |
| `main.cpp`, 2800 lines | Split up, done | Knobs, scenes, missions and extensions would all land in it |
| Buildroot, own Linux | Put off | Raspberry Pi OS starts fast enough. Comes back with the kit |
| Everything about the deck | Put off | The software shows what the deck needs |

## 15. Open

1. Name.
2. Everything about the deck that section 3 leaves open.
3. Lua for screens and apps: decided when extensions start.
