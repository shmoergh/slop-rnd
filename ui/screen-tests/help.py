# writing with the list, and the view that explains
from common import *
code="""tempo 240

kick: bd*4

bass
  notes 0*8
  sound supersaw
  lpf 800
"""
u=UI(B,code,P,keyboard=True)
for i in range(12): u.pic('r%02d'%i); time.sleep(.13)
time.sleep(2.6)
D='\x1b[B'; UP='\x1b[A'
for k in [D]*7+['\x1b[F']: u.keys(k,.02)
u.keys('\r',.1); u.keys('rev',.2); u.pic(1); u.keys('erb',.2); u.pic(2)
u.keys('\t',.2); u.pic(3); t=text(u); ok('  lpf 800\n  room \n' in t,'the first one is taken',t)
u.keys('\t',.2); t=text(u); ok('  room .4\n' in t,'and an example of its value',t)
u.keys('\r',.1); u.keys('s',.2); u.keys(D,.1); u.keys(D,.1); u.keys(UP,.1); u.pic(4); u.keys('\r',.2); t=text(u); print(t.split('\n')[9:12])
u.keys('\x1a',.1); u.keys('\x1a',.1); u.keys('\x1a',.1); u.keys('\x1a',.2)
t=text(u); print(repr(t[-40:]))
u.keys('\r',.1); u.keys('lp',.2); u.keys('\r',.2); t=text(u); ok('\n  lp\n' in t,'Enter is Enter when nothing was chosen',t)
u.keys('sha',.2); u.keys('\x1b',.4); u.keys('\t',.2); t=text(u); ok('  sha  ' in t,'Escape closes it',t)
ok(u.alive(),'alive'); u.close()

u=UI(B,code,P+'b',keyboard=True); time.sleep(4)
u.keys('\x10',.6)
for k in [D]*7: u.keys(k,.02)
u.tap(740,976,.6); u.pic(1)
raw.clear(); u.tap(300,1015+76+16+35,.6); t=text(u); print(t.split('\n')[4:9]); ok('  lpf sine 200 to 4000 over 8\n' in t,'an example in place of the line',t); u.pic(2)
u.keys('\x1a',.3); ok('  lpf 800\n' in text(u),'one undo',text(u))
u.tap(700,1015,.4); u.pic(3)
u.tap(100,1070,.4); u.pic(4)
u.tap(300,1015+76+16,.5); t=text(u); print(t.split('\n')[4:10]); ok(t.count('\n  ')>=4,'taken',t)
u.keys('\x1bOP',.4); u.pic(5); ok(u.alive(),'alive')
u.tap(180,28,.12); u.pic(6); time.sleep(.3); u.pic(7); u.tap(80,28,.1); u.pic(8); time.sleep(.3)
u.tap(310,976,.09); u.pic(9); u.close()
print('bad',bad)
