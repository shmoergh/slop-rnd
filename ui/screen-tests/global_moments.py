# global through starting, loading, scenes, a knob, stop, safety, and by hand
from common import *
code='''tempo 240

global
  compress .3
    attack .05
  low knob 1 -12 to 12

kick: bd*4
  sidechain control
    release .4

bass
  notes 0*8
  sound supersaw
  sidechain knob 2
'''
u=UI(B,code,P,keyboard=True,midi=True); d=u.root+'/'; os.makedirs(d+'home/patterns',exist_ok=True)
folder=os.path.dirname(u.file); open(folder+'/plain.slop','w').write('tempo 240\n\nhats: hh*4\n'); open(folder+'/with.slop','w').write('tempo 240\n\nglobal\n  high 3\n\nhats: hh*4\n')
time.sleep(2.5)
def load(n):
    u.keys('\x1b',.15); u.keys('\x06',.3); names=sorted(x for x in os.listdir(folder) if x.endswith('.slop')); u.keys('\x1b[A'*9,.1); u.pic('files'); u.keys('\x1b[B'*n,.15); u.keys('\r',2.6)
ok(E.on==1 and E.glob[0]==.3,'counts from the start, like the tempo',E.glob)
u.keys('\x10',.8); u.pic(1); ok(E.on==1 and E.glob[0]==.3 and E.glob[1]==.05,'play starts it',E.glob); lo=E.glob[3]
u.tap(640,976,.3); u.drag(230,1050,330,1050); t=text(u); u.pic(2); ok('low knob 1 -12 to 12' in t and E.glob[3]>lo+3,'the dial turns the knob',(lo,E.glob)); 
# by hand
n=t.split('\n').index('  compress .3'); u.tap(330,136+28*n,.2); u.keys('\x1b[F\x7f7\x05',.4); ok(E.glob[0]==.7,'by hand',E.glob)
u.keys('\x7fx\x05',.4); u.pic(3); ok(E.glob[0]==.7,'a mistake changes nothing',E.glob); u.keys('\x7f7\x05',.3)
u.keys('\x1b.',.5); u.keys('\x10',.8); ok(E.on==1 and E.glob[0]==.7,'after a stop',E.glob)
seen=[]
for i in range(3):
    load(i); cur=open(folder+'/.open').read().strip() if os.path.exists(folder+'/.open') else 't'; t=open(folder+'/'+cur+'.slop').read(); seen.append((t.count('global'),'high 3' in t,E.on,E.glob[5])); u.pic('l%d'%i)
print(seen); ok(all((g>0)==bool(o) and h==(x==3) for g,h,o,x in seen) and len(set(seen))>1,'a piece brings its own',seen)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
