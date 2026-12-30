# the library on the screen, with what is really sent
from common import *
code='''tempo 240

kick: bd*4
  gain 1

hats: hh*8

bass
  notes 0 ~ 0 3
  root <a1 a1 f1 g1>
  sound supersaw
  lpf 700

stabs
  chords <am7 am7 fmaj7 g6>
  sound superpwm
'''
u=UI(B,code,P); time.sleep(2.5)
u.tap(120,136+28*2,.2); u.keys('\x10',.6)
ok(set(cnt())>={'bd','hh','supersaw'},'plays',cnt())
u.keys('\x0c',.4); u.pic(1)                       # library on kick
u.tap(28+188+90,190,.4); u.pic(2); h=cnt(); t=text(u)
ok(3>=h.get('bd',0)>=1,'half is heard',h); ok(t==code,'not on the card while trying')
u.keys('\x1b',.4); h=cnt(); ok(h.get('bd',0)>=3,'escape brings back',h); ok(text(u)==code,'and the text')
u.tap(90,190,.2); u.tap(28+3*188+90,190,.2); u.keys('\r',.4); t=text(u); ok('kick: bd bd bd [bd ~ ~ bd]\n  gain 1' in t,'push taken',t); u.pic(3)
u.keys('f',.3); u.pic(4); u.keys('\x1b',.3); u.tap(142+40,420,.3); u.pic(5); u.keys('\r',.3); t=text(u); ok('bd*2 bd bd' in t or 'bd bd' in t,'step',t)
# a whole beat has several parts, with a new one
u.keys('\x1b[6~\x1b[6~\x1b[6~\x1b[6~',.4); u.tap(90,190,.6); u.pic(6); h=cnt(); ok('cp' in h,'the new part is heard',h)
u.keys('\x1b',.4); h=cnt(); ok('cp' not in h and 'hh' in h,'and gone',h)
# a melody for the bass
u.tap(150,75,.3); u.pic(7); u.tap(50,115,.2)
u.tap(28+2*188+90,190+96,.5); u.pic(8); h=cnt(); ok(h.get('supersaw',0)>=6,'acid',h)
u.pic(9); u.pic(10); u.keys('\r',.3); t=text(u); print(t[t.index('bass'):t.index('stabs')]); ok('scale a1 minor' in t and 'add <0 0 -2 -1>' in t and 'root' not in t,'follows the chords')
u.keys('s',.3); u.keys('t',.3); u.keys('a',.4)
# keep
u.keys('\x0b',.5); u.pic(11); k=glob.glob(u.root+'/library/melodies/*.slop'); ok(len(k)==1,'kept',k); print(open(k[0]).read() if k else '')
u.tap(28+90,190,.3); u.keys('\x7f'*8+'night',.2); u.pic(12); u.keys('\r',.3); ok(os.path.exists(u.root+'/library/melodies/night.slop'),'renamed',glob.glob(u.root+'/library/*/*'))
u.tap(310,1230,.4); u.pic(13); ok(os.path.exists(u.root+'/library/removed/night.slop'),'removed',glob.glob(u.root+'/library/*/*'))
# a sound
u.keys('\r',.2); u.tap(290,75,.4); u.tap(50,115,.2); u.tap(28+2*188+90,190,.6); u.pic(14); h=cnt(); ok('supersaw' not in h,'a sound of its own',h)
u.keys('\r',.3); t=text(u); ok('sound acid' in t and 'synth acid' in t and '# lpf 700' in t,'taken',t)
u.tap(80,1074,.8); u.pic(18); u.keys('\x1b',.5); u.keys('\x0c',.4); u.tap(290,75,.4); u.keys('e',.5); u.pic(19); u.keys('\x1b',.5); u.keys('\x0c',.4); u.pic(15); u.keys('\x1b.',.3)
u.tap(200,28,.4); u.tap(530,75,.5); u.pic(16); u.tap(530+40*3,75,.1); u.tap(520+20,75,.3); u.pic(17)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
