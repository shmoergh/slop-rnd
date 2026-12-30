# what can be touched, a word about holding, and more parts than sets of effects
from common import *
import glob
code='tempo 240\n\nkick: bd*4\n\nbass\n  notes 0*8\n  sound supersaw\n\nscene drop\n  kick\n\nscene calm\n  bass\n'
u=UI(B,code,P,keyboard=True); time.sleep(3.4)
def told():
    f=glob.glob(u.root+'/home/.config/slop2/settings'); s=open(f[0]).read() if f else ''
    return next((l.split()[1] for l in s.split('\n') if l.startswith('hold ')),'0')
# under the code, with the cursor on an empty line
u.keys('\x1b[B',.1); u.keys('\x1bOP',.6); u.pic(1); u.tap(720,1050,.4); u.pic(2); u.tap(110,1050,.4); u.pic(3); u.keys('\x1bOP',.4)
# a page of its own on the others, and away again
F1='\x1bOP'
for n,k in (('library','\x0c'),('pieces','\x06'),('sound','\x0f'),('samples','\x0e')):
    u.keys(k,.8); a=u.raw(); u.keys(F1,.6); u.pic('sheet_'+n); b=u.raw(); ok(a!=b,n+' has a list'); u.tap(400,600,.7); u.pic('back_'+n)
    u.keys(F1,.5); u.keys(F1,.5); u.keys(F1,.5); u.keys('x',.6); u.keys(F1,.5); u.tap(80,1240,.6); u.keys(k,.6)
ok(text(u)==code,'nothing was typed or changed',text(u))
u.keys('\x0c',.6); u.keys(F1,.5); u.keys('\x11',.5); u.pic('off'); u.keys('\x1b',.5); u.pic('stay'); u.tap(80,28,.6)
# the word about holding: three times
for i in range(5):
    u.tap(200,75,4.3 if i else .4); 
    if not i: u.pic('hint'); time.sleep(4)
ok(told()=='3','three times',told()); u.close()
u=UI(B,code,P+'b',keyboard=True); time.sleep(3.4)
u.tap(200,75,.3); ok(told()=='1','once',told()); u.down(200,75) if hasattr(u,'down') else None; time.sleep(.7); u.up() if hasattr(u,'up') else None; time.sleep(.3); u.pic('held'); ok(told()=='3','not any more after holding',told()); u.close()
# thirteen parts with a room
names=[a+b for a in 'abcd' for b in 'xyzw'][:14]
code='tempo 240\n\n'+'\n'.join(f'{n}: hh\n  room .3\n' for n in names[:13])+f'\n{names[13]}: cp\n'
u=UI(B,code,P+'c',keyboard=True); time.sleep(3.4)
u.keys('\x10',.5); u.pic('share'); ok(cnt(.5).get('hh',0)>10,'all are heard'); ok(u.alive(),'alive'); u.close()
print('bad',bad)
