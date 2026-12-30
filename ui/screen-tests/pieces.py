import sys
from drive import *; from engine import Engine
import glob
B=sys.argv[1]; P=''
E=Engine(); code=open(HERE+'/session.slop').read()
bad=0
def ok(x,what):
    global bad
    if not x: bad+=1; print('NOT OK',what)
def ls(): return sorted(os.path.relpath(f,u.root+'/p') for f in glob.glob(u.root+'/p/**',recursive=True) if os.path.isfile(f))
# a folder of its own
u=UI(B,code,P+'f1',keyboard=True); time.sleep(1); u.close()
import drive
class V(UI): pass
os.makedirs(u.root+'/p',exist_ok=True)
def start():
    global pid
    u.pid,u.fd=pty.fork()
    if u.pid==0:
        os.environ.update(SLOP_ROOT=u.root,HOME=u.root+'/home'); e=os.open(u.root+'/err',os.O_WRONLY|os.O_CREAT); os.dup2(e,2)
        os.execv(f'{S}/{B}',[B,u.root+'/p/session.slop'])
    threading.Thread(target=u.drain,daemon=True).start()
p=u.root+'/p/'
open(p+'session.slop','w').write(code); open(p+'session.before-squares.slop','w').write('a: bd\n')
open(p+'house beat.slop','w').write('tempo 120\n\nkick: bd*4\nhats: ~ hh ~ hh\nbass: bas*8\n  notes 0 0 3 5\n'); os.utime(p+'house beat.slop',(time.time()-3*86400,)*2)
open(p+'cargo bay.slop','w').write('tempo 98\n\nkick: bd ~ ~ bd\nrim: ~ rm\n  hury 2\n'); os.utime(p+'cargo bay.slop',(time.time()-86400,)*2)
start(); time.sleep(2.6)
u.keys('\x10',.8)                                  # play all
u.tap(200,28,.4); u.tap(600,75,.4); u.pic('files')
u.tap(290,1240,.4); u.pic('kept'); ok('takes/session/1.slop' in ls(),'keep makes take 1'); print(open(p+'takes/session/1.slop').readline().strip())
u.tap(290,1240,.3); ok(len([f for f in ls() if 'takes' in f])==1,'same again')
u.tap(80,28,.2); n=[i for i,l in enumerate(code.split('\n')) if l.startswith('kick:')][0]; u.tap(120,136+28*n,.2); u.keys('\x14',.3); u.pic('muted'); u.keys('\x13',.3); ok('takes/session/2.slop' in ls(),'ctrl s on the code page'); print(open(p+'takes/session/2.slop').readline().strip())
u.keys('\x06',.3); u.tap(150,195,.2); u.pic('take'); u.tap(80,1240,.12); u.pic('coming'); time.sleep(2.6); u.pic('landed')
u.keys('\x1b[B',.2); u.pic('other'); u.keys('\r',2.8); u.pic('cargo'); time.sleep(1.2)
ok(open(p+'.open').read()=='cargo bay\n','open is noted'); ok(open(p+'session.slop').read()==code,'session untouched')
u.keys('\x06',.3); u.pic('cargo_code'); u.keys('\x06',.2)
u.tap(730,1240,2.9); time.sleep(1.2); ok(open(p+'.open').read()=='session\n','undo brings the session back')
u.tap(150,120,.2); u.keys('\x7f'*8); u.keys('night/shift',.2); u.pic('naming'); u.keys('\r',.4); print(ls())
ok(os.path.exists(p+'nightshift.slop') and not os.path.exists(p+'session.slop'),'renamed'); ok(open(p+'.open').read()=='nightshift\n','noted')
for i in range(8):                                 # many takes
    u.keys('\x06',.15); u.keys(' ',.05); u.keys('\x13',.15); u.keys('\x06',.2)
u.pic('many'); u.tap(150,200,.2); u.pic('older'); u.drag(400,900,400,300); u.pic('scrolled')
u.alive() or print('DEAD'); u.close(); start(); time.sleep(2.6); u.keys('\x06',.4); u.pic('again'); ok(open(p+'.open').read()=='nightshift\n','still open after a restart')
u.keys('\x10',.5); 
for s in range(1): u.drag(400,900,400,100); u.pic('end')
u.close(); print('bad',bad)
