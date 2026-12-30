# everything together, compressor and sidechain, with what is really sent
from common import *
code='''tempo 240
scale a minor

kick: bd*4

hats: hh*8

bass
  notes 0 ~ 0 3
  sound supersaw
  lpf 700

stabs
  chords <am7 fmaj7>
  sound superpwm
  # sidechain .9
'''
def has(sound,word,w=.6):
    time.sleep(.3); n=len(raw); time.sleep(w); l=[m for m in raw[n:] if sound in m]; return bool(l) and all(word in m for m in l)

def val(sound,word,w=.8):
    time.sleep(.5); n=len(raw); time.sleep(w); out=[]
    for m in raw[n:]:
        if sound in m and word in m: j=m.index(word); j+=(len(word)//4+1)*4; out.append(m[j:j+4])
    return out
u=UI(B,code,P,keyboard=True); time.sleep(2.5)
u.keys('\x10',.6); u.tap(640,976,.5); u.pic(1)
before=text(u); u.drag(340,1160,400,1160); ok(text(u)==before,'no dial without a part that leads'); u.pic(2)
u.tap(518,1147,.4); u.pic(3)
u.drag(340,1160,420,1160); t=text(u); ok('kick: bd*4\n  sidechain control\n    release .46' in t,'writes release',t); u.pic(4)
k=val(b'bd\0',b'sidekey'); ok(len(k)>2 and len(set(k))==len(k),'another number at every note',k)
ok(b'siderelease' in [m for m in raw if b'bd\0' in m][-1],'sent')
u.drag(340,1160,20,1160); t=text(u); ok('    release .11\n' in t or '    release .0' in t or '    release .1' in t,'shorter',t); ok(t.count('release')==1,'once')
u.keys('\x1a',.3); t=text(u); ok('release .46' in t,'undo in one step',t)
# written as a knob
r=t.split('\n').index('    release .46'); u.tap(500,136+28*r,.2); u.keys('\x1b[F\x7f\x7f\x7fknob 3 .1 to .9\x05',.5); u.drag(340,1160,420,1160); t=text(u); u.pic(5)
ok('release knob 3 .1 to .9 at' in t,'turns the knob',t)
u.tap(518,1147,.4); t=text(u); ok('release' not in t and 'control' not in t,'all of it goes',t)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
