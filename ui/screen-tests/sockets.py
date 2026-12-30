import sys; B=sys.argv[1]
from drive import *; from concurrent.futures import ThreadPoolExecutor
SESS=open(HERE+'/session.slop').read()
Y=lambda row:10+28*row+14
SQ=lambda k:(776,177+190*(k-1))
def check(w,ok,x=''): print(('ok   ' if ok else 'FAIL ')+w,'' if ok else repr(x))
def pull(u,k,x,row,up=True): u.drag(*SQ(k),x,Y(row),12,up)
def dbl(u,k): u.tap(*SQ(k),wait=.08); u.tap(*SQ(k),wait=.2)
def main_():
    u=UI(B,SESS,'sq',keyboard=True,midi=True); time.sleep(2.8); u.pic('0')
    u.key(29,57); time.sleep(.5)
    pull(u,1,400,9,False); u.pic('pull'); u.up(); time.sleep(.3); u.pic('on')
    t=u.text(); check('connect a module','  lpf knob 1 30 to 16000 at 700 follow env .4\n' in t,t[:120])
    os.write(u.midi,bytes([0xB0,1,127])); time.sleep(.1); u.pic('turn'); t=u.text(); check('controller turns it','at 16000 follow env .4' in t,t[:120])
    pull(u,2,300,8); t=u.text(); check('without ends','super knob 2 at .8\n' in t,t[:120])
    pull(u,3,300,9); u.pic('taken'); t=u.text(); check('taken stays','knob 3' not in t,t[:150])
    dbl(u,1); u.pic('off'); t=u.text(); check('double tap frees','  lpf 16000 follow env .4\n' in t,t[:120])
    u.tap(*SQ(3)); u.pic('hint'); t=u.text(); 
    u.key(29,44); t=u.text(); check('undo','lpf knob 1 30 to 16000 at 16000' in t,t[:120])
    pull(u,3,300,4); u.pic('refuse'); t=u.text(); check('tempo refused','tempo 124\n' in t)
    check('alive',u.alive()); u.close()
def below():
    c='tempo 120\n\nhats: 808oh*16\n  swing 8\n  gain [.9 .75 1.05 .8]*4 # é ok\n  pan .6\n\nb: bd*4\n  hurry 2\n  every 4: gain .5\n'
    u=UI(B,c,'bel',keyboard=True); time.sleep(2.8); u.key(29,57); time.sleep(.3)
    pull(u,1,300,8); t=u.text(); check('pattern gets a line below','# é ok\n  gain * knob 1 0 to 2 at 1\n  pan .6' in t,t); u.pic('a')
    pull(u,2,300,7); pull(u,3,300,10); pull(u,4,300,13); u.pic('b'); t=u.text(); check('swing, pan, hurry','swing knob 2 2 to 16 at 8\n' in t and 'pan knob 3 at .6\n' in t and 'hurry knob 4 .25 to 4 at 2' in t,t)
    for k in (1,2,3,4): dbl(u,k)
    t=u.text(); check('all free',t==c.replace('# é ok\n','# é ok\n  gain * 1\n'),t)
    u.close()
def quiet():
    eng=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); eng.bind(('127.0.0.1',57120)); eng.settimeout(.3)
    def notes(sec):
        n=[];e=time.time()+sec
        while time.time()<e:
            try: m=eng.recv(65536)
            except socket.timeout: continue
            if b'/dirt/play' in m or b'cycle' in m: n.append(m)
        return n
    u=UI(B,'tempo 120\n\na: hh*8\n  room .2\n\nb: bd*8\n','q',keyboard=True); time.sleep(2.8); notes(.5)
    pull(u,1,300,7); check('silent before play',not notes(.8))
    u.key(29,57); check('plays',len(notes(1))>3)
    u.key(29,52); notes(.4); dbl(u,1); check('stopped stays stopped',not notes(.8)); pull(u,1,300,7); check('still stopped',not notes(.8))
    u.key(29,57); n=notes(1.2); check('both parts play again, with the bus',any(b'bd' in m for m in n) and any(b'room' in m for m in n),len(n))
    u.key(29,57); notes(.4); dbl(u,1); check('pause stays',not notes(.8)); u.key(29,57); check('goes on',len(notes(1))>3)
    # not run yet
    u.key(103); [u.key(108) for _ in range(3)]; u.key(107); u.keys('5',.1); pull(u,1,300,7); u.pic('unrun'); t=u.text(); check('unrun edit stays unrun','room knob 1 at .25' in t,t)
    check('alive',u.alive()); u.close()
def scroll():
    u=UI(B,SESS,'scr',keyboard=True); time.sleep(3.6)
    u.down(*SQ(2)); time.sleep(.03)
    for i in range(1,11): u.move(776-40*i,367+int(52*i)); time.sleep(.02)
    time.sleep(2.2); u.pic('a'); u.move(376,600); time.sleep(.2); u.pic('b'); u.up(); time.sleep(.3); u.pic('c'); t=u.text(); check('connected further down',t.count('knob 2')==1,t)
    u.drag(300,300,300,880); u.pic('d'); 
    # hold a square and turn the real one is in main; page change while pulling
    u.drag(*SQ(3),400,400,up=False); u.keys('\x0f',.6); u.pic('page'); u.up(); u.keys('\x0f',.6); u.pic('back'); t2=u.text(); check('page change drops the line',t2==t,t2); check('alive',u.alive()); u.close()
with ThreadPoolExecutor() as e:
    for f in [e.submit(x) for x in (main_,below,scroll)]:
        try: f.result()
        except Exception as x: print('FAIL',repr(x))
