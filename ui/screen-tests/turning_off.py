# the page that asks, the way the picture goes, and what the Pi is told
from common import *
def pi(name,answers,code='tempo 240\n\nkick: bd*4\n\nbass\n  notes 0*8\n  sound supersaw\n'):
    """With programs of its own in place of busctl and systemctl."""
    d=f'{S}/bin_{name}'; os.makedirs(d,exist_ok=True)
    for f,does in answers.items(): open(f'{d}/{f}','w').write('#!/bin/sh\n'+does+'\n'); os.chmod(f'{d}/{f}',0o755)
    try: os.remove(d+'/told')
    except OSError: pass
    u=UI(B,code,name,keyboard=True,env={'PATH':d+':'+os.environ['PATH'],'BIN':d}); time.sleep(3.4); return u,d
told=lambda d: open(d+'/told').read() if os.path.exists(d+'/told') else ''
yes={'busctl':"echo 's \"yes\"'",'systemctl':'echo "$@" >> $BIN/told'}
u,d=pi(P,yes); u.keys('\x10',.6); home=u.raw()
u.tap(760,28,.6); u.pic(1); u.tap(560,740,.6); ok(told(d)=='','stay'); u.pic(2)
u.tap(760,28,.5); u.keys('\x1b',.5); u.tap(760,28,.5); u.tap(300,300,.5); u.keys('\x11',.5); u.keys('x',.5); ok(told(d)=='' and 'x' not in text(u).replace('x1',''),'Escape, a tap beside it and a letter stay',text(u))
ok(cnt(.5).get('bd',0)>0,'the music goes on')
u.keys('\x1b[F #end',.1); u.tap(760,28,.6); u.tap(200,740,.1)
for i in range(7): u.pic('fall%d'%i); time.sleep(.07)
time.sleep(1.2); u.pic(3); ok(told(d)=='poweroff\n','told once',told(d)); ok('#end' in open(u.file).read(),'saved before')
n=len(heard); time.sleep(.5); ok(len(heard)==n,'silent')
u.keys('abc\r\x11',.4); u.tap(200,740,.3); ok(told(d)=='poweroff\n','and nothing after it'); ok(u.alive(),'alive'); u.close()
u,d=pi(P+'n',{'busctl':"echo 's \"challenge\"'",'systemctl':'echo "$@" >> $BIN/told'})
u.keys('\x11',.5); u.pic(1); u.tap(200,740,.5); u.keys('\x1bq',.5); u.keys('\r',.5); ok(told(d)=='','not without leave'); u.pic(2); ok(u.alive(),'alive'); u.close()
u,d=pi(P+'f',{'busctl':"echo 's \"yes\"'",'systemctl':'echo no; exit 1'})
u.keys('\x11',.5); u.keys('\r',1.9); u.pic(1); u.keys('\x10',.6); ok(cnt(.5).get('bd',0)>0,'it goes on when that fails'); ok(u.alive(),'alive')
err=open(u.root+'/err').read(); ok(err=='no\n','and says why',err); open(u.root+'/err','w').close(); u.close()
print('bad',bad)
