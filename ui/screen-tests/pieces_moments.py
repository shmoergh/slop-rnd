# odd moments: loading at the start, stopped, paused, from the sound page, twice, new pieces, a card that can't be written
import sys
from drive import *; from engine import Engine
import glob
B=sys.argv[1]; E=Engine(); code=open(HERE+'/session.slop').read(); bad=0
def ok(x,w):
    global bad
    if not x: bad+=1; print('NOT OK',w)
u=UI(B,code,'g1',ready=False); time.sleep(1); d=u.root+'/'
other='tempo 98\n\nsynth hauler\n  pulse\n  out\n\nkick: bd ~ ~ bd\nbass: hauler*8\n  lpf knob 1 200 to 4000 at 900\n'
open(d+'cargo bay.slop','w').write(other)
def cur(): return open(d+'.open').read().strip() if os.path.exists(d+'.open') else 't'
def go(n,w=2.8):                                   # the nth piece in the list
    u.keys('\x1b',.15); u.keys('\x06',.25); u.keys('\x1b[B'*n,.15); u.keys('\r',w)
go(1,.4); time.sleep(1.3); ok(cur()=='cargo bay','before the sound is ready')
open(d+'tmp/superdirt-ready','w').write('x'); time.sleep(3.2)
u.keys('\x10',.8); u.pic('early')
u.keys('\x1b.',.3); go(1,.3); time.sleep(1.3); ok(cur()=='t','while stopped, at once'); u.pic('stopped'); u.keys('\x1b',.2); u.keys('\x10',.8); u.pic('started')
u.keys('\x10',.3); go(1,.3); time.sleep(1.3); ok(cur()=='cargo bay','in a pause'); u.keys('\x10',.5)
go(1,.1); u.keys('\x0f',.1); u.keys('\x0f',2.6); time.sleep(1.2); ok(cur()=='t','gone to other pages meanwhile'); u.pic('page')
go(1,.1); u.keys('\x1a',.2); time.sleep(3); ok(cur()=='t','undo while it waits'); u.pic('undone')
go(1,.05); u.keys('\r',.05); u.keys('\r',2.8); time.sleep(1.2); ok(cur()=='cargo bay','three times')
u.keys('\x1b',.1); u.keys('\x06',.2)
y=[r for r in range(110,900,24)]
n0=len(glob.glob(d+'*.slop')); 
for yy in (120+72*2+90,120+72*2): 
    if len(glob.glob(d+'*.slop'))==n0: u.tap(150,yy,3.4)
u.pic('new'); time.sleep(1); ok(len(glob.glob(d+'*.slop'))==n0+1,'a new piece'); print(cur(), repr(open(d+cur()+'.slop').read()))
u.keys('\x1b',.2); u.keys('# hello ',.1); u.keys('\x1a',.2); time.sleep(1.4); print(repr(open(d+cur()+'.slop').read()[:30]))
print(sorted(os.path.relpath(f,d) for f in glob.glob(d+'takes/**',recursive=True) if os.path.isfile(f)))
before=cur(); os.chmod(d+'takes',0o500); [os.chmod(f,0o500) for f in glob.glob(d+'takes/*')]
u.keys('\x1b',.2); u.keys('y',.1); go(1,2.8); time.sleep(1); ok(cur()==before,'nothing is loaded when nothing can be kept'); u.pic('full')
os.chmod(d+'takes',0o755); [os.chmod(f,0o755) for f in glob.glob(d+'takes/*')]
ok(u.alive(),'alive'); u.close(); print('bad',bad)
