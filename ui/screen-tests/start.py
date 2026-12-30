# the start, picture by picture
from common import *
code='tempo 120\n\nscene drop\n  kick\n  bass\n    lpf 900\n\nkick: bd*4\n\nbass\n  notes 0*8\n  sound supersaw\n  lpf knob 1 200 to 4000\n\n'+''.join('p%02d: bd*4\n  gain .%d\n  res knob %d\n\n'%(i,i%9+1,i%3+2) for i in range(9))
u=UI(B,code,P,keyboard=True); t=time.time(); os.environ.get('X')
for k,at in enumerate((.25,.5,.75,1.0,1.25,1.45,1.9,2.6)):
    time.sleep(max(0,t+at-time.time())); u.pic(k+1)
time.sleep(4); u.pic(9)
u.tap(440,136+28*3,.2)
u.close()
u=UI(B,code,P+'k',keyboard=True); time.sleep(.35); u.keys('\x1b',.25); u.pic(1); ok(u.alive(),'a key ends it'); u.tap(130,92,.3); u.close()
print('bad',bad)
