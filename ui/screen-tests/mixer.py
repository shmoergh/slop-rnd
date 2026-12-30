# the mixer
from common import *
code='''tempo 240

kick: bd*4

hats: hh*8
  gain [.9 .75]*4

bass
  notes 0*8
  sound supersaw
  gain .9

lead
  notes 0*2
  sound superpwm
  gain knob 1 0 to 1.5 at 1
'''.replace("\\","")
def heardnow(w=.6): n=len(heard); time.sleep(w); return ' '.join(sorted({h[1] for h in heard[n:]}))
u=UI(B,code,P,keyboard=True); time.sleep(3.6)
u.tap(530,976,.3); u.pic(1); X=lambda i:28+92*i+46; Y=1080
u.tap(X(0)-15,1166,.2); ok(text(u)==code,'nothing before it plays')
u.keys('\x10',.8); u.pic(2)
u.drag(X(0),Y,X(0),Y+30); t=text(u); print(t.split('\n')[2:5]); ok('kick: bd*4\n  gain .' in t,'a new gain',t)
time.sleep(.5); m=[m for m in raw if b'bd\0' in m][-1]; ok(b'gain' in m,'and it is heard')
u.drag(X(1),Y,X(1),Y+20); t=text(u); ok('  gain [.9 .75]*4\n  gain * .' in t,'a pattern',t); u.drag(X(1),Y,X(1),Y+20); t=text(u); ok(t.count('gain *')==1,'only one line',t); u.pic(3)
u.drag(X(2),Y,X(2),Y-90); t=text(u); ok('superSAW'.lower() in t and '  gain 1.5' in t,'up to the top',t)
u.drag(X(3),Y,X(3),Y+30); t=text(u); ok('gain knob 1 0 to 1.5 at .' in t,'a knob turns',t)
a=t; u.keys('\x1a',.2); t=text(u); ok(t!=a and 'at 1' in t,'undo',t)
u.keys('\x1a',.2); t=text(u); ok('  gain .9' in t,'undo the next in one step',t)
time.sleep(.4); ok(heardnow()=='bd hh superpwm supersaw','all',heardnow())
u.tap(X(0)-15,1166,.5); ok('bd' not in heardnow().split(),'mute'); u.pic(4)
u.tap(X(0)-15,1166,.5); ok('bd' in heardnow().split(),'and back')
u.tap(X(2)+15,1166,.5); h=heardnow(); ok(h=='supersaw','solo',h); u.pic(5)
u.tap(X(2)+15,1166,.5); ok(heardnow()=='bd hh superpwm supersaw','and back')
# they are words in the code
M=lambda i:u.tap(X(i)-15,1166,.4); SO=lambda i:u.tap(X(i)+15,1166,.4)
M(1); t=text(u); ok('hats: hh*8\n  mute\n' in t,'mute is written',t); M(1); ok('mute' not in text(u),'and taken away')
SO(1); SO(0); t=text(u); ok(t.count('solo')==1 and 'kick: bd*4\n  solo\n' in t,'solo moves',t); ok(heardnow()=='bd','and is heard',heardnow()); u.pic(6)
M(2); ok(heardnow()=='bd','mute under a solo changes nothing yet'); SO(0); h=heardnow(); ok(h=='bd hh superpwm','but it does after it',h)
u.keys('\x1a',.3); ok(heardnow()=='bd','undo is heard',heardnow()); u.keys('\x1a',.3); ok(heardnow()=='bd' and 'mute' not in text(u),'one undo for each'); u.keys('\x1a',.3); ok(heardnow()=='hh','and one for a solo that moved',heardnow())
u.keys('\x1b.',.3); SO(0)
ok(u.alive(),'alive'); u.close()
# from silence nothing else is heard, not for a moment
u=UI(B,code.replace('  sound superpwm\n','  sound superpwm\n  solo\n').replace('kick: bd*4\n','kick: bd*4\n  mute\n'),P+'s',keyboard=True); time.sleep(3.6)
n=len(heard); u.keys('\x10',1); h=sorted({x[1] for x in heard[n:]}); ok(h==['superpwm'],'solo from the first note',h)
u.keys('\x13',.3); import glob; t=open(glob.glob(u.root+'/takes/t/*')[0]).readline(); ok(t=='# playing bass hats kick lead\n','a take says who is there, the code who is silent',t)
u.tap(530,976,.3); u.tap(X(3)+15,1166,.4); h=heardnow(); ok(h=='hh superpwm supersaw','the muted one stays silent',h)
ok(u.alive(),'alive'); u.close()
u=UI(B,'tempo 120\n\n'+''.join('part%d: bd*4\n\n'%i for i in range(18)),P+'m',keyboard=True); time.sleep(3.6); u.tap(530,976,.3); u.keys('\x10',.6); u.pic(1); u.drag(28+46*15+20,Y,28+46*15+20,Y+40); t=text(u); ok('part15: bd*4\n  gain .' in t,'the sixteenth',t); ok(u.alive(),'alive'); u.close()
print('bad',bad)
