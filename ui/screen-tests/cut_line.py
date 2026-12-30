# the line under the code, and half a line above it
from common import *
code='tempo 120\n\n'+''.join('p%02d: bd*4\n  gain .%d\n  lpf %d\n\n'%(i,i%9+1,900+i) for i in range(14))
def half(shown=True):                      # what is lit in the half line, and in the closing line
    r=u.raw(); px=lambda x,y:r[(y*800+x)*4:(y*800+x)*4+3]
    L=[y for y in range(700,1190) if len({px(x,y) for x in range(0,800,7)})==1 and px(0,y)!=px(0,y-3) and px(0,y)!=px(0,y+4)]
    if not L: return None
    y=L[0]; back=px(3,y+6); return y,sum(px(x,yy)!=back for yy in range(y-13,y) for x in range(50,500)),sum(px(x,yy)!=back for yy in range(y+3,y+10) for x in range(0,800))
u=UI(B,code,P,keyboard=True); time.sleep(4); u.pic(1)
got=[]
for i in range(6): 
    got.append(half()); u.drag(300,600,300,570); time.sleep(.2)
print(got); ok(all(g and g[1]>60 for g in got),'a cut line at every place',got); u.pic(2)
u.drag(300,900,300,150); u.drag(300,900,300,150); u.pic(3); g=half(); print(g); ok(g and g[1]==0,'nothing more at the end',g)
u.tap(640,976,.3); u.tap(518,1147,.4); u.pic(4)
u.tap(290,976,4.5); u.pic(5); g=half(); print(g); ok(bool(g),'and without the panel',g)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
