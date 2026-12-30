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
u=UI(B,code,P,keyboard=True); time.sleep(2.5); K=28*31
u.tap(120,136+28*3,.2); u.keys('\x10',.6)
u.tap(640,976,.5); u.pic(1); E.hot=1
ok(E.on==0,'rests without a global')
u.drag(60,1050,160,1050); t=text(u); ok(t.startswith('tempo 240\nscale a minor\n\nglobal\n  compress .25\n\nkick'),'a dial makes the block',t); ok(E.on==1 and E.glob[0]==.25,'and is heard',E.glob)
u.drag(300,1050,400,1050); u.drag(500,1050,420,1050); t=text(u); ok('  low 6\n  mid -4.8\n' in t,'equalizer',t); ok(E.glob[3:]==[6,-4.8,0],'heard',E.glob); u.pic(2)
u.keys('\x1a',.3); ok(E.glob[4]==0,'undo is heard',E.glob); u.keys('\x19',.3); ok(E.glob[4]==-4.8,'redo too',E.glob)
u.tap(200,1160,.2); u.pic(3)
u.tap(518,1147,.4); t=text(u); print(t); ok('kick: bd*4\n  sidechain control' in t and '  lpf 700\n  sidechain .5' in t and t.count('sidechain')==3,'kick leads',t)
ok(has(b'bd\0',b'sidekey') and has(b'supersaw',b'sidechain') and not has(b'hh\0',b'side') and not has(b'superpwm',b'side'),'sent'); u.pic(4)
u.tap(571,1147,.4); t=text(u); ok('kick: bd*4\n\n' in t and 'hats: hh*8\n  sidechain control' in t and t.count('sidechain')==3,'hats take it',t); ok(has(b'hh\0',b'sidekey') and not has(b'bd\0',b'side'),'sent')
u.keys('\x1a',.3); t=text(u); ok('kick: bd*4\n  sidechain control' in t and 'hats: hh*8\n\n' in t,'undo',t)
u.tap(518,1147,.4); t=text(u); ok('control' not in t and 'sidechain .5' in t,'and off',t)
# by hand
u.keys('\x1a',.2); u.keys('\x1a',.2); t=text(u); ok(t.count('sidechain')==1 and 'global' in t,'back at the start',t)
r=[i for i,l in enumerate(t.split('\n')) if l.startswith('kick')][0]; u.tap(600,136+28*r-28*0,.3); u.pic(5); u.keys('\x1b[F\rsidechain control\x05',.5); t=text(u); print(t)
ok('kick: bd*4\n  sidechain control' in t and '  lpf 700\n  sidechain .5' in t,'typed',t); u.pic(6)
u.tap(350,976,.4); u.pic(7)
# without the block there is none
a=t.split('\n').index('global'); u.tap(200,136+28*a,.3); u.pic(8); 
u.keys('\x01'+'\x7f',.2); time.sleep(1.4); ok(E.on==0,'gone with the text',E.glob)
u.keys('\x1a',.3); ok(u.alive(),'alive'); u.close(); print('bad',bad)
