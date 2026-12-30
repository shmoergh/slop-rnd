"""Stand-in for the audio server: answers questions about levels and the wave."""
import socket,struct,math,threading,time
class Engine:
    def __init__(self):
        self.s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); self.s.bind(('127.0.0.1',57110)); self.asked=0; self.loud=1.0; self.sets=0; self.much=None
        threading.Thread(target=self.run,daemon=True).start()
    def one(self,m,a):
        if m[:8]==b'/c_getn\0':
            self.asked+=1; n=struct.unpack('>i',m[16:20])[0]; t=time.time()*2%1; k=self.loud*(1.4 if getattr(self,'hot',0) else .8)*(1-t)
            v=([self.loud*x for x in (.5,.25,.1,.03,.4,.2,.05,.02,0,0,0,0)]+[100.0,k,4*(1-t),max(0,1-3*t)])[:n]
            self.s.sendto(b'/c_setn\0'+self.pad(b',ii'+b'f'*n)+struct.pack('>ii%df'%n,15600,n,*v),a)
        elif m[:8]==b'/b_getn\0':
            t=time.time(); v=[self.loud*(.35*math.sin((i-100)%512/512*2*math.pi*5+t)+.15*math.sin((i-100)%512/512*2*math.pi*23+t*3)) for i in range(512)]
            self.s.sendto(b'/b_setn\0'+self.pad(b',iii'+b'f'*512)+struct.pack('>iii512f',262143,0,512,*v),a)
        elif m[:8]==b'/status\0':
            self.n=getattr(self,'n',0)+1; c=(6,7,9,30,12,8)[self.n%6]
            self.s.sendto(b'/status.reply\0\0\0'+self.pad(b',iiiiiffdd')+struct.pack('>5i2f2d',1,2,3,4,5,c,c,48000,48000),a)
        elif m[:8]==b'/c_setn\0':
            i=m.index(b'\0',9)//4*4+4; f,n=struct.unpack('>ii',m[i:i+8])
            if f==15640: self.glob=[round(x,3) for x in struct.unpack('>%df'%n,m[i+8:])]
            else: self.much=struct.unpack('>13f',m[-52:])
        elif m[:6]==b'/n_run': self.on=struct.unpack('>i',m[-4:])[0]
        elif m[:6]==b'/c_set': self.sets+=1
    def pad(self,b): return b+b'\0'*(4-len(b)%4)
    def run(self):
        while True:
            m,a=self.s.recvfrom(8192)
            if m[:8]==b'#bundle\0':
                i=16
                while i<len(m): n=struct.unpack('>i',m[i:i+4])[0]; self.one(m[i+4:i+4+n],a); i+=4+n
            else: self.one(m,a)
