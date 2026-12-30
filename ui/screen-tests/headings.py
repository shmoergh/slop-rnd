import sys
from drive import *; from engine import Engine
B=sys.argv[1]; E=Engine(); bad=0
code=open(HERE+'/four_scenes.slop').read()
u=UI(B,code,'x'+('a' if 'asan' in B else ''),keyboard=True); time.sleep(2.6)
def ok(x,w):
    global bad
    if not x: bad+=1; print('NOT OK',w)
u.key(56,22); u.tap(130,92); time.sleep(.6); u.drag(300,800,300,240,n=14); time.sleep(.3); u.pic('scrolled'); a=u.raw()
u.keys('',5); u.pic('a')
# find a heading by its text row: try rows until the page changes
for r in range(4,28):
    y=136+28*r-0
    u.tap(120,y,.35)
    if open(f'{S}/{u.name}_a.png','rb').read() and u.raw()[(75*800+40)*4:(95*800+200)*4]!=a[(75*800+40)*4:(95*800+200)*4]: break
u.pic('opened'); print('row',r); u.key(1); time.sleep(.3); u.pic('returned')
u.key(56,24); time.sleep(.5); u.key(56,24); time.sleep(.3); u.key(56,33); time.sleep(.3); u.pic('files'); u.key(56,33); time.sleep(.3); u.pic('home')
u.key(56,48); time.sleep(.2); u.pic('hid'); 
for i in range(3): u.drag(300,1000,300,300,n=14)
time.sleep(.3); u.pic('end'); ok(u.alive(),'alive'); u.close(); print('bad',bad)
