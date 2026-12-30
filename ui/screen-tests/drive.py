"""Runs the UI in the stand-in. Steps: keys, touches, waits, pictures."""
import os,pty,sys,time,struct,subprocess,shutil,select,socket,threading
HERE=os.path.dirname(os.path.abspath(__file__))
S=os.environ['SLOP_TESTS_OUT']                 # the programs, the pictures and what each test wrote
_o=int(os.environ.get('SLOP_PORTS','0'))
class _Sock(socket.socket):
    def bind(self,a): return super().bind((a[0],a[1]+_o) if a[1] in (57110,57120) else a)
socket.socket=_Sock
class UI:
    def __init__(self,binary,code,name,ready=True,midi=False,keyboard=False,env={}):
        self.name=name; self.root=f'{S}/run_{name}'; shutil.rmtree(self.root,ignore_errors=True)
        for f in ('dev/input','dev/snd','sys/class/input','tmp'): os.makedirs(f'{self.root}/{f}')
        os.symlink(f'{HERE}/fonts',f'{self.root}/fonts')
        for i,n in ([(0,'Goodix Touchscreen')]+([(1,'USB Keyboard')] if keyboard else [])):
            os.makedirs(f'{self.root}/sys/class/input/event{i}/device',exist_ok=True)
            open(f'{self.root}/sys/class/input/event{i}/device/name','w').write(n+'\n')
            os.mkfifo(f'{self.root}/dev/input/event{i}')
        self.touch=os.open(f'{self.root}/dev/input/event0',os.O_RDWR|os.O_NONBLOCK)
        if keyboard: self.kb=os.open(f'{self.root}/dev/input/event1',os.O_RDWR|os.O_NONBLOCK)
        if midi:
            os.mkfifo(f'{self.root}/dev/snd/midiC1D0'); self.midi=os.open(f'{self.root}/dev/snd/midiC1D0',os.O_RDWR|os.O_NONBLOCK)
        open(f'{self.root}/dev/fb0','wb').write(b'\0'*(800*1280*4))
        os.makedirs(f'{self.root}/home/logs',exist_ok=True)
        if ready: open(f'{self.root}/tmp/superdirt-ready','w').write('ready')
        self.file=f'{self.root}/t.slop'; open(self.file,'w').write(code)
        self.pid,self.fd=pty.fork()
        if self.pid==0:
            os.environ.update(SLOP_ROOT=self.root,HOME=f'{self.root}/home',**env)
            e=os.open(f'{self.root}/err',os.O_WRONLY|os.O_CREAT); os.dup2(e,2)
            os.execv(f'{S}/{binary}',[binary,self.file])
        threading.Thread(target=self.drain,daemon=True).start()
    def drain(self):
        try:
            while os.read(self.fd,4096): pass
        except OSError: pass
    def keys(self,s,wait=.15): os.write(self.fd,s.encode()); time.sleep(wait)
    def ev(self,fd,*evs):
        os.write(fd,b''.join(struct.pack('=qiiHHi' if struct.calcsize('l')==8 else '=iiHHi',int(time.time()),int(time.time()%1*1e6),0,t,c,v) for t,c,v in evs))
    def down(self,x,y): self.ev(self.touch,(3,0,x),(3,1,y),(1,0x14a,1),(0,0,0))
    def move(self,x,y): self.ev(self.touch,(3,0,x),(3,1,y),(0,0,0))
    def up(self): self.ev(self.touch,(1,0x14a,0),(0,0,0))
    def tap(self,x,y,wait=.2): self.down(x,y); time.sleep(.05); self.up(); time.sleep(wait)
    def drag(self,x,y,x2,y2,n=10,up=True):
        self.down(x,y); time.sleep(.03)
        for i in range(1,n+1): self.move(x+(x2-x)*i//n,y+(y2-y)*i//n); time.sleep(.02)
        if up: self.up(); time.sleep(.15)
    def key(self,*codes,wait=.08):
        for c in codes: self.ev(self.kb,(1,c,1),(0,0,0)); time.sleep(.01)
        for c in reversed(codes): self.ev(self.kb,(1,c,0),(0,0,0)); time.sleep(.01)
        time.sleep(wait)
    def pic(self,n): 
        p=f'{S}/{self.name}_{n}.png'; subprocess.run(['python3',f'{HERE}/png.py',f'{self.root}/dev/fb0',p]); return p
    def raw(self): return open(f'{self.root}/dev/fb0','rb').read()
    def text(self): time.sleep(1.3); return open(self.file).read()
    def alive(self): return os.waitpid(self.pid,os.WNOHANG)==(0,0)
    def close(self):
        import signal
        os.kill(self.pid,signal.SIGTERM); 
        try: os.waitpid(self.pid,0)
        except ChildProcessError: pass
        e=open(f'{self.root}/err').read(); 
        if e: print('stderr:',e[:500])
