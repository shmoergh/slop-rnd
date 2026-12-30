# Screen tests

They run the whole screen program on a Mac and use it as a person does: they tap, drag and type, and then look at the code, at the picture and at the notes that were sent.

```bash
ui/screen-tests/run.sh
```

It takes about a minute and a half. `run.sh mixer scenes` runs only those two, and `run.sh --address` also looks for wrong use of memory. The pictures go to a folder outside the project, which is named at the end.

| File | What it is |
|---|---|
| `run.sh` | Builds the program and runs the tests side by side |
| `drive.py` | Starts the program, and taps, drags and types |
| `engine.py` | Stands in for the audio server: levels, the wave, the load |
| `common.py` | Stands in for SuperDirt, and hears which notes are sent |
| `stand-in/` | Stands in for the parts of Linux that the program needs: the screen, touch, keyboards |
| `fonts/` | Terminus Font, the letters of the Pi's console, with its own licence |

`stand-in/shim.hpp` sends every path such as `/dev/fb0` to a folder of the test, so nothing on the Mac is touched.
