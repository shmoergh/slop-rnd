import sys; B=sys.argv[1]
from drive import *; from concurrent.futures import ThreadPoolExecutor
K=dict(ctrl=29,shift=42,dot=52,enter=28,m=50,z=44,space=57,down=108,end=107)
def check(what,ok,extra=''): print(('ok   ' if ok else 'FAIL ')+what,'' if ok else repr(extra))
def safety():
    u=UI(B,'tempo 300\n\nkick: bd*4\n  lpf knob 1 200 to 4000 at 1000\n\nhat: hh*8\n','safe',keyboard=True,midi=True); time.sleep(2.6)
    u.key(29,57); time.sleep(7.2)
    u.keys('\x1b[B\x1b[B\x1b[F'); u.keys(' cp'); u.keys('\x05')     # change kick, run
    os.write(u.midi,bytes([0xB0,1,127])); time.sleep(.2)
    t=u.text(); check('changed','kick: bd*4 cp' in t and 'at 4000' in t,t)
    u.key(29,42,52); time.sleep(.3); u.pic(1); t=u.text(); check('back to safety','kick: bd*4\n  lpf knob 1 200 to 4000 at 1000' in t,t)
    u.key(29,44); t=u.text(); check('undo of that','bd*4 cp' in t,t)
    u.key(29,52); time.sleep(.2); u.pic(2); u.key(29,57); time.sleep(.3); u.pic(3)
    check('alive',u.alive()); u.close()
def typing():
    u=UI(B,'a: bd\n','typ',keyboard=True); time.sleep(2.6)
    os.makedirs(u.root+'/home/.config/slop2',exist_ok=True)
    u.key(107); u.key(57); u.key(26,wait=.03); u.key(48,wait=.03); u.key(32,wait=.03); u.key(27,wait=.03); u.key(42,9)
    t=u.text(); check('direct typing',t=='a: bd [bd]*\n',t)
    u.key(3); u.key(29,28); time.sleep(.3)
    u.key(29,30); u.key(29,46); u.key(107); u.key(28); u.key(29,47); t=u.text(); check('select all, copy, paste',t.count('a: bd [bd]*2')==2,t)
    u.keys('\x06',.4); u.tap(700,1160,.3); u.pic(1); u.keys('\x1b',.3); check('layout',open(u.root+'/home/.config/slop2/settings').read()=='keyboard de\n' or open(u.root+'/home/.config/slop2/settings').read().startswith('keyboard'))
    # pull out the keyboard, terminal still works
    os.remove(u.root+'/dev/input/event1'); os.close(u.kb); time.sleep(1.4); u.keys('x'); t=u.text(); check('terminal after unplugging','x' in t,t); u.pic(2)
    check('alive',u.alive()); u.close()
def sound():
    u=UI(B,'synth hauler\n  saw .8\n  lpf knob 1 200 to 4000 at 700 follow env .4\n    res knob 2 at .3\n  env\n  out .8\n\na: hauler*2\n','snd',midi=True); time.sleep(2.6)
    u.keys('\x0f',.8); u.pic(1); os.write(u.midi,bytes([0xB0,1,127])); time.sleep(.3); u.pic(2); t=u.text(); check('sound page knob','at 4000 follow env .4' in t,t)
    # pair: finger on knob 5 while turning
    u.keys('\x0f',.6); u.tap(440,964); u.down(60,1170); time.sleep(.1); os.write(u.midi,bytes([0xB0,9,20])); time.sleep(.2); u.up(); time.sleep(.2)
    s=open(u.root+'/home/.config/slop2/settings').read(); check('pairing',s=='midi 1 1\nmidi 9 5\n',s)
    u.keys('\x1a',.2); t=u.text(); check('undo of a knob','at 700 follow' in t,t); u.pic(3)
    check('alive',u.alive()); u.close()
def latency():
    eng=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); eng.bind(('127.0.0.1',57110)); eng.settimeout(.5)
    u=UI(B,'tempo 130\n\na: hh*16\n  lpf knob 1 200 to 4000 at 700\n\nb: bd*4\n','lat',midi=True); time.sleep(2.6); u.keys('\x10'); time.sleep(.5)
    d=[]
    import random; random.seed(1)
    for i in range(120):
        while select.select([eng],[],[],0)[0]: eng.recv(4096)
        v=(i*37)%127; t0=time.perf_counter(); os.write(u.midi,bytes([0xB0,1,v]))
        want=200*20**(v/127)
        while True:
            m=eng.recv(4096)
            if m[:6]==b'/c_set' and abs(struct.unpack('>f',m[-4:])[0]-want)<.5: break
        d.append((time.perf_counter()-t0)*1000); time.sleep(random.random()*.05)
    d.sort(); print('knob to engine on the Mac: median %.2f ms, worst %.2f ms'%(d[60],d[-1])); u.close()
def terminal():
    u=UI(B,'key 5 hold\n  hurry 2\nkey 6 mute a\nkey 7 dance\n\na: hh*4\n','ter'); time.sleep(2.6)
    u.keys('\x10',.3); u.keys('\x1b[15~',.2); u.keys('\x1b[17~',.2); u.keys('\x1b[18~',.3); u.pic(1); u.keys('\x10',.2); u.keys('\x1b.',.2); u.pic(2)
    for i in range(4): u.keys('\x1bOS',.4)
    check('alive',u.alive()); u.close()
def plug():
    u=UI(B,'a: bd\n  lpf knob 1 200 to 300\n','plug'); time.sleep(2.6)
    os.mkfifo(u.root+'/dev/snd/midiC2D0'); m=os.open(u.root+'/dev/snd/midiC2D0',os.O_RDWR|os.O_NONBLOCK); time.sleep(1.4)
    os.write(m,bytes([0xB3,74,127])); time.sleep(.2); t=u.text(); check('controller plugged in later','at 300' in t,t); u.close()
with ThreadPoolExecutor() as e:
    for f in [e.submit(x) for x in (safety,typing,sound,latency,terminal,plug)]: 
        try: f.result()
        except Exception as x: print('FAIL',repr(x))
