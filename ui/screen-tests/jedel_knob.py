import sys
from drive import *; from engine import Engine
import re
E=Engine(); bad=0
def ok(x,w,*m):
    global bad
    if not x: bad+=1; print('NOT OK',w,*m)
code='tempo 120\n\nscene a\n  hats\n    lpf knob 4 200 to 4000 at 900\n    gain .5\n  kick: gain knob 5 0 to 1 at .5\n\nkick: bd*4\n  gain knob 1 0 to 1 at .5\n\nhats: hh*8\n  pan knob 3 at .5\n'
u=UI(sys.argv[1],code,'v1',keyboard=True,env={'JEDEL':'1'}); time.sleep(2.6)
def at(n): time.sleep(1.2); return float(re.search(r'knob %d .*?at (\S+)'%n,u.text())[1])
def turn(c,n,w=.15,*mod):
    for i in range(n): u.key(*mod,c,wait=w)
turn(115,8); ok(abs(at(1)-.6)<.003,'8 slow clicks up',at(1)); u.pic('turned')
turn(114,4); ok(abs(at(1)-.55)<.003,'4 down',at(1))
turn(115,4,.15,42); ok(abs(at(1)-.56)<.003,'4 with shift',at(1))
u.key(113); u.pic('chosen'); turn(114,40,.0); ok(at(3)==0,'quickly to the end',at(3))
u.key(113); turn(115,2); a=at(4); ok(a>900,'inside a scene',a); u.key(113); turn(115,2); ok(abs(at(5)-.525)<.003,'after a colon in a scene',at(5)); u.key(113); turn(114,2); ok(abs(at(1)-.535)<.003,'round again',at(1))
u.tap(776,557); turn(115,4); ok(abs(at(3)-.05)<.003,'chosen by a finger',at(3))
u.down(60,92); time.sleep(.6); u.up(); time.sleep(.1); u.tap(200,150); u.pic('edit'); u.drag(776,367,190,276); time.sleep(.2); ok('fast knob 2' in u.text() or 'gain knob 2' in u.text(),'pulled into a scene',u.text()); u.pic('pulled'); u.tap(730,964); u.key(113); turn(115,1); u.pic('pads'); ok(u.alive(),'alive'); u.close(); print('bad',bad)
