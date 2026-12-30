# the library with scenes, stopped music, an empty piece and the scale of the piece
from common import *
code='''tempo 240

scene intro
  hats

scene drop
  kick hats

kick: bd*8

hats: hh*8
'''
u=UI(B,code,P,keyboard=True); time.sleep(2.5)
u.keys('\x0c',.3); u.keys('\t\x1b[C',.8); u.pic(1); h=cnt(); ok('hh' in h and len(h)==2,'from silence the first scene and the new part',h)
u.keys('\x1b',.4); h=cnt(); ok(h=={},'silent again',h); ok(text(u)==code,'same text',text(u))
u.keys('\x1b[C',.6); u.keys('\r',.5); t=text(u); print(t); ok('  hats bass' in t,'in the scene',t)
u.keys('\x1b',.3); h=cnt(); ok('supersquare' in h,'goes on',h); u.pic(2)
before=text(u); u.keys('\x0c',.3); u.keys('\x1b[C',.4); u.keys('\x1a',.3); ok(text(u)==before,'undo ends the trial'); ok(u.alive(),'alive')
u.keys('\x1b[C\x1b[C',.5); u.keys('\x1b[13~',.1); u.keys('\x1bOR',.6); t=text(u); ok(t!=before,'a scene change takes it'); h=cnt(); ok('bd' in h,'the other scene',h); u.pic(6)
u.keys('\x1b.',.3)
u.close()
u=UI(B,'tempo 240\nscale a minor\n\nlead\n  notes 0 2 4 7\n  sound supersaw\n',P); time.sleep(2.5); u.keys('\x10',.6); h=cnt(); ok('supersaw' in h,'scale of the piece',h)
u.keys('\x1b[A\x1b[A\x1b[A\x1b[A\x1b[A\x1b[Bx',.2); u.pic(3); u.keys('\x7f\x05',.2)
u.keys('\x0c\t',.3); u.keys('\x1b[5~',.2); u.keys('\t\t\x1b[C',.4); u.pic(4); u.keys('\x1b',.2); ok(u.alive(),'alive'); u.close()
u=UI(B,'',P,ready=False); time.sleep(1); u.keys('\x0c',.3); u.keys('\x1b[C',.3); u.pic(5); u.keys('f',.2); u.keys('\r\x1b',.3); ok(u.alive(),'alive before the sound'); u.close()
print('bad',bad)
