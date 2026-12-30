import sys
from drive import *; from engine import Engine
E=Engine(); bad=0
head='tempo 120\n\nkick: bd*4\n  gain knob 1 0 to 1 at .5\n\n'
code=head+''.join('p%d: ~\n'%i for i in range(60))+'\nhats: hh*8\n  pan knob 3 at .5\n'
L=code.split('\n'); word={1:(3,2+4),3:(next(i for i,l in enumerate(L) if 'pan knob' in l),2+3)}
sq={1:177,3:557}; CW,CH=14,28; BACKG=None
u=UI(sys.argv[1],code,'v3'); time.sleep(2.6)
def px(raw,x,y): o=(y*800+x)*4; return raw[o:o+3]
def check(name,scroll):
    global bad
    raw=u.raw(); u.pic(name); back=px(raw,745,100)
    for k,(line,right) in word.items():
        x1=57+right*CW+7; y1=136+(line-scroll)*CH; x0,y0=752,sq[k]; hits=n=0
        for y in range(130,900,3):
            if not min(y0,y1)+6<y<max(y0,y1)-6: continue
            x=x0+(x1-x0)*(y-y0)/(y1-y0)
            if not 60<x<748: continue
            n+=1; hits+=any(px(raw,int(x)+d,y+e)!=back for d in (-1,0,1) for e in (-1,0,1))
        good=n==0 or hits/n>.95
        if not good: bad+=1
        print(name,'knob',k,'word at y',y1,'on its line %d of %d'%(hits,n),'' if good else 'NOT OK')
check('top',0)
for i in range(1,4):
    u.drag(300,700,300,700-10*CH,n=20); time.sleep(1.6)
    raw=u.raw(); check('scrolled%d'%i,i*10)
print('bad',bad,'alive',u.alive()); u.close()
