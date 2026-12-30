"""For tests that look at what is really sent: listens in the place of SuperDirt."""
import sys
from drive import *; from engine import Engine
import re,glob
B=sys.argv[1]; P=os.path.basename(sys.argv[0])[:-3]; E=Engine(); bad=0
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(('127.0.0.1',57120)); heard=[]; raw=[]
def listen():
    while True:
        m=s.recv(65536)
        if b'/dirt/play' in m:
            n=[x[1].decode() for x in re.finditer(rb's\0\0\0([a-z0-9]{2,})\0',m) if (x.start()-m.index(b'/dirt/play'))%4==0 and x[1]!=b'cps']; raw.append(m); heard.append((time.time(),n[0] if n else '?'))
threading.Thread(target=listen,daemon=True).start()
def cnt(w=1.0):
    time.sleep(.3); n=len(heard); time.sleep(w); d={}
    for a in heard[n:]: d[a[1]]=d.get(a[1],0)+1
    return d
def text(u): time.sleep(1.4); return u.text()
def ok(x,w,*more):
    global bad
    if not x: bad+=1; print('NOT OK',w,*more)
