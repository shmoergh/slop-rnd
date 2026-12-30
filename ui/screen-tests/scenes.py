# scenes on the screen, with what is really sent
import sys
from drive import *; from engine import Engine
import glob,re
B=sys.argv[1]; P='s'+('a' if 'asan' in B else ''); E=Engine(); bad=0
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('127.0.0.1',57120)); heard=[]
def listen():
    while True:
        m=s.recv(65536)
        if b'/dirt/play' in m: heard.append((time.time(),re.search(rb'(?<![a-z])s\0\0\0([a-z0-9]{2,})',m)[1].decode(),b'cutoff' in m))
threading.Thread(target=listen,daemon=True).start()
def now(w=.5):
    time.sleep(.15); n=len(heard); time.sleep(w); return ' '.join(sorted({a[1]+('~' if a[2] else '') for a in heard[n:]}))
def ok(x,w,*more):
    global bad
    if not x: bad+=1; print('NOT OK',w,*more)
code='''tempo 240

scene intro
  hats
  stabs
    lpf 400

scene drop
  kick hats
  bass

scene break
  stabs nothere

key 3 mute kick

kick: bd*8

hats: hh*8

bass: bass3*8

stabs: hoover*8
  gain .7
'''
u=UI(B,code,P+'1',keyboard=True); time.sleep(2.6)
def go(*a,w=1.4): u.keys(*a); time.sleep(w)

go('\x10',w=.5); ok(now()=='hh hoover~','play starts the first scene',now()); u.pic('intro')
u.keys('\x1bOS',.25); u.pic('coming'); time.sleep(1.2); ok(now()=='bass3 bd hh','a pad',now()); u.pic('drop')
go('\x1bOQ'); ok(now()=='hh hoover~','F2',now())
go('\x1bOS'); ok(now()=='bass3 bd hh','F4, as F3 has a job',now())
go('\x1bOR',w=.2); ok(now()=='bass3 hh','F3 mutes',now())
go('\x13',w=.3)                                    # a take of the drop with the kick muted
print(open(glob.glob(u.root+'/takes/t/*')[0]).readline().strip())
go('\x1b[15~'); ok(now()=='hoover','a scene with a part that is not there',now()); u.pic('missing')
go('\x1bOS',w=.05); go('\x1bOQ'); ok(now()=='hh hoover~','two quickly: the last counts',now())
go('\x1bOS',w=.05); go('\x1b.',w=.3); ok(now()=='','stop'); go('\x10',w=.4); ok(now()=='bass3 hh','stopped on the way, then play, and what is muted stays muted',now()); go('\x1bOR',w=.4); ok(now()=='bass3 bd hh','the key brings it back',now())
go('\x10',w=.2); ok(now()=='','pause'); go('\x1bOQ'); ok(now()=='hh hoover~','from a pause',now())
# take comes back with its scene
go('\x06',w=.3); u.tap(150,200,.2); u.pic('take'); go('\r',w=2.6); ok(now()=='bass3 hh','the take, kick muted',now()); u.pic('taken'); go('\x1b',w=.2)
# edit the scene and run it
u.tap(300,136+28*3,.2); go('\x1bOQ')
n=code.split('\n').index('    lpf 400'); u.tap(400,136+28*n,.2); u.keys('\x7f'*3); u.keys('900',.2); u.pic('edited'); go('\x05'); ok(now()=='hh hoover~','run it',now()); u.pic('ran')
u.tap(440,964); u.pic('keys'); u.tap(350,964); u.pic('part')
u.keys('\x05'); u.keys('\x12',.4); ok(u.alive(),'alive after back to safety'); u.pic('back')
u.close(); ok(True,''); print('bad',bad)
