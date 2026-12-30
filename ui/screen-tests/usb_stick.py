# removing pieces and takes, and a copy of everything on a stick and back
from common import *
import glob,shutil
code='tempo 240\n\nkick: bd*4\n'
d=f'{S}/bin_{P}'; stick=f'{S}/{P} card'; shutil.rmtree(stick,ignore_errors=True); os.makedirs(stick); os.makedirs(d,exist_ok=True)
open(d+'/udisksctl','w').write('''#!/bin/sh
mkdir -p "$SLOP_ROOT/proc"; echo "$1" >> "$SLOP_ROOT/asked"
if [ "$1" = mount ]; then [ -f "$SLOP_ROOT/refuse" ] && { echo "Error: GDBus.Error:org.freedesktop.UDisks2.Error.NotAuthorizedCanObtain"; exit 1; }
sleep 1; printf '%s\\n' "/dev/sda1 $STICK vfat rw 0 0" > "$SLOP_ROOT/proc/mounts"; else : > "$SLOP_ROOT/proc/mounts"; fi
'''); os.chmod(d+'/udisksctl',0o755)
env={'PATH':d+':'+os.environ['PATH'],'STICK':stick.replace(' ','\\040')}
def files(top): return sorted(os.path.relpath(f,top) for f in glob.glob(top+'/**',recursive=True) if os.path.isfile(f))
u=UI(B,code,P,keyboard=True,env=env); r=u.root+'/'
open(r+'other one.slop','w').write('tempo 100\n\nhats: hh*8\n'); os.utime(r+'other one.slop',(time.time()-9000,)*2)
os.makedirs(r+'takes/other one'); 
for i in (1,2,3): open(r+f'takes/other one/{i}.slop','w').write(f'# playing hats\ntempo 10{i}\n\nhats: hh*8\n')
os.makedirs(r+'library/beats'); open(r+'library/beats/mine.slop','w').write('kick: x*4\n')
time.sleep(3.2); u.keys('\x13',.3); u.keys('\x06',.6); u.pic(1)
mine=lambda: [f for f in files(r) if f.endswith('.slop')]
all_=mine(); print(all_)
# the open one stays, its take can go, and both come back
u.keys('\x1b[3~',.3); ok(mine()==all_,'the open piece stays'); u.keys('\x1b[D',.2); u.pic(2); u.tap(90,1155,.4); u.pic(3)
ok('removed/takes/t/1.slop' in mine() and 'takes/t/1.slop' not in mine(),'a take goes',mine()); u.keys('\x1a',.3); ok(mine()==all_,'and comes back',mine())
u.keys('\x1b[B',.3); u.pic(4); u.tap(90,1155,.4); m=mine(); ok('removed/other one.slop' in m and 'removed/takes/other one/2.slop' in m and 'other one.slop' not in m,'a piece goes with its takes',m); u.pic(5)
u.keys('\x1a',.3); ok(mine()==all_,'and comes back',mine())
u.keys('\x1b[B',.2); u.keys('\x1b[3~',.3); open(r+'other one.slop','w').write('tempo 77\n'); u.keys('\x1a',.4); ok(open(r+'other one.slop').read()=='tempo 77\n','nothing is written over'); os.remove(r+'other one.slop'); shutil.move(r+'removed/other one.slop',r+'other one.slop'); shutil.move(r+'removed/takes/other one',r+'takes/other one')
u.tap(80,28,.4); u.keys('\x06',.5)
# out
os.makedirs(r+'sys/block/sda/sda1'); os.makedirs(r+'sys/block/mmcblk0'); time.sleep(1.4); u.pic(6)
def row():                                     # the frames of the two buttons
    a=u.raw(); return next(y for y in range(900,150,-1) if all(a[(y*800+x)*4:(y*800+x)*4+3]==a[(y*800+60)*4:(y*800+60)*4+3]!=a[((y-4)*800+x)*4:((y-4)*800+x)*4+3] for x in range(60,390,30)))-30
y=row(); u.tap(200,y,.4); u.pic(7); time.sleep(2.4); u.pic(8)
c=glob.glob(stick+'/slop2/*'); ok(len(c)==1 and re.fullmatch(r'\d{4}-\d\d-\d\d \d\d\.\d\d',os.path.basename(c[0])),'one copy, with the time',c)
ok([f for f in files(c[0]) if f.endswith('.slop')]==mine(),'all of it',files(c[0])); ok(open(r+'proc/mounts').read()=='','let go')
u.tap(200,y,3); c=sorted(glob.glob(stick+'/slop2/*')); ok(len(c)==2,'the next one is beside it',c)
# back: what is gone, what changed, and nothing twice
time.sleep(8); before=mine(); u.tap(600,y,3); ok(mine()==before,'nothing is new'); u.pic(9)
os.remove(r+'other one.slop'); os.remove(r+'takes/other one/2.slop'); os.remove(r+'library/beats/mine.slop'); open(r+'library/beats/mine.slop','w').write('kick: x*8\n')
u.keys('\x06',.3); u.keys('\x1b[F  # changed',.2); time.sleep(2.4); now_=open(u.file).read(); u.keys('\x06',1.4)
u.tap(600,row(),3); u.pic(10); m=mine(); print(m)
ok(open(r+'other one.slop').read().startswith('tempo 100'),'a piece that was gone'); ok(sorted(open(f).read()[15:24] for f in glob.glob(r+'takes/other one/*'))==['tempo 101','tempo 102','tempo 103'],'and its take')
ok(open(u.file).read()==now_ and any(open(f).read().endswith('\n'+code) for f in glob.glob(r+'takes/t/*')),'the changed one stays, the old one is a take')
ok(open(r+'library/beats/mine.slop').read()=='kick: x*8\n' and open(r+'library/beats/mine 2.slop').read()=='kick: x*4\n','ideas side by side',m)
# without leave, a full stick, and none
open(r+'refuse','w').close(); u.tap(200,row(),1.6); u.pic(11); os.remove(r+'refuse')
n=len(glob.glob(stick+'/slop2/*')); os.chmod(stick+'/slop2',0o500); time.sleep(8); u.tap(200,row(),3); u.pic(12); os.chmod(stick+'/slop2',0o755); ok(len(glob.glob(stick+'/slop2/*'))==n,'nothing half done')
shutil.rmtree(r+'sys/block/sda'); time.sleep(8); u.pic(13)
ok(u.alive(),'alive'); u.close(); print('bad',bad)
