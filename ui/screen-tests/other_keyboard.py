import sys
from drive import *; from engine import Engine
E=Engine(); bad=0
code='tempo 120\n\nkick: bd*4\n  gain knob 1 0 to 1 at .5\n'
u=UI(sys.argv[1],code,'v2',keyboard=True); time.sleep(2.6)
u.pic('before')
for c in (115,115,114,113,115): u.key(c)
u.tap(776,177); time.sleep(.6)
for c in (115,113): u.key(c)
time.sleep(1.2)
if u.text()!=code: bad+=1; print('NOT OK an ordinary keyboard changed it',u.text())
u.pic('after'); u.key(35); time.sleep(1.2)
if 'h' not in u.text().split('tempo')[0]: bad+=1; print('NOT OK typing',u.text())
print('alive',u.alive()); u.close(); print('bad',bad)
