import sys
from drive import *; from engine import Engine
B=sys.argv[1]; E=Engine(); bad=0
def ok(x,w,*m):
    global bad
    if not x: bad+=1; print('NOT OK',w,*m)
code='''tempo 240

scene intro
  hats
  stabs
    lpf 400

scene drop
  kick hats

kick: bd*8

hats: hh*8

stabs: hoover*8
  gain .7

lead: low*4

bass: low*8

synth low
  saw .8
  out .8
'''
u=UI(B,code,'w'+('a' if 'asan' in B else ''),keyboard=True); time.sleep(2.6)
def rd(): time.sleep(2.1); return open(u.file).read()
def row(n): return 136+28*n
A,CTL=56,29
def hold(x,y): u.down(x,y); time.sleep(.6); u.up(); time.sleep(.2)
# rows: 0 tempo 2 kick 4 hats 6 stabs 7 gain 9 lead 11 bass 13 low
u.pic('start')
u.tap(670,row(2)); t=rd(); ok('hats kick' not in t and 'scene intro\n  hats kick\n  stabs' in t or 'scene intro\n  hats kick' in t,'mark puts it in',t[:120]); u.pic('mark')
u.tap(670,row(2)); ok(rd()==code,'mark takes it out')
u.key(A,57); time.sleep(1.3); u.tap(690,row(6)); time.sleep(.1); u.pic('m2'); ok('kick hats stabs' in rd(),'stabs into drop')
u.key(A,44); ok(rd()==code,'undo')
# carry stabs from intro (playing) to drop with its lines
u.drag(80,row(6),200,92,n=12,up=False); u.pic('carry'); u.up(); time.sleep(.2); t=rd(); ok('scene drop\n  kick hats\n  stabs\n    lpf 400\n' in t,'carried with its lines',t[:150]); u.key(A,44)
u.drag(80,row(6),200,500,n=12); ok(rd()==code,'dropped on nothing')
# copy a scene
hold(210,92); u.pic('menu'); u.tap(210,150); t=rd(); ok('scene drop2\n  kick hats\n\nkick:' in t,'scene copied',t[:160]); u.pic('copied')
hold(210,92); u.tap(330,150); u.pic('edit'); u.keys('\r',.1); u.keys('lead',.1); u.pic('typed'); t=rd(); ok('scene drop\n  lead\n  kick hats' in t,'edit a scene',t[:200])
u.key(1); u.pic('left'); u.key(A,44); u.key(A,44); u.key(A,44); u.key(A,44); u.key(A,44); u.key(A,44); time.sleep(.2); ok(rd()==code,'all undone',rd()[:200]); u.key(1)
# cursor skips the scenes
u.tap(200,row(2)); u.key(103); u.key(103); u.keys('x',.1); t=rd(); ok('tempo 240x' in t or 'xtempo' in t or 'tempo' in t.split('\n')[0] and 'x' in t.split('\n')[0],'up from the first part',t[:60]); u.key(A,44)
u.tap(60,row(2)); u.key(102); u.key(14); ok(rd()==code,'backspace joins nothing hidden')
# copy a part, by touch and key
hold(80,row(6)); u.pic('pmenu'); u.tap(80,row(6)+50); t=rd(); ok('stabs2: hoover*8\n  gain .7\n\nlead' in t,'part copied',t); u.key(A,44)
u.tap(200,row(2)); u.key(A,32); t=rd(); ok('kick: bd*8\n\nkick2: bd*8\n\nhats' in t,'copied by key',t); u.key(A,44)
# tidy, open the shared sound, own copy
u.key(A,22); t=rd(); ok('lead: low*4\nsynth low\n  saw .8\n  out .8\n\nbass: low*8' in t,'tidy',t); u.pic('tidy')
u.tap(200,row(12)); time.sleep(.5); u.pic('sound'); u.key(1); u.pic('back')
u.tap(200,row(14)); u.pic('at')
u.key(A,24); time.sleep(.5); u.pic('bass'); u.tap(690,80); time.sleep(.3); u.pic('own'); u.key(1); t=rd(); ok('bass: bass*8' in t and 'synth bass\n  saw .8' in t,'a sound of its own',t); u.pic('ownback')
u.key(A,44); ok('bass: low*8' in rd(),'undone')
# new scene from what plays, remove
u.tap(295,92); t=rd(); u.pic('new'); print(t[:260])
hold(80,row(2)); u.tap(80+350,row(2)+50); t=rd(); ok('kick' not in t,'kick is gone everywhere',t[:250]); u.pic('gone'); u.key(A,44)
# panel
u.tap(290,976); u.pic('hid'); u.tap(500,1172); u.pic('shown'); u.key(A,48); u.key(A,48)
u.key(A,50); u.key(A,52); u.pic('stop'); u.key(A,30); u.pic('all'); u.key(1)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
