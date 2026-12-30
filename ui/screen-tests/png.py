import sys,zlib,struct
raw=open(sys.argv[1],'rb').read(); W,H=800,1280
rows=b''.join(b'\0'+b''.join(bytes((raw[i+2],raw[i+1],raw[i])) for i in range(y*W*4,(y+1)*W*4,4)) for y in range(H))
c=lambda t,d: struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
open(sys.argv[2],'wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>IIBBBBB',W,H,8,2,0,0,0))+c(b'IDAT',zlib.compress(rows))+c(b'IEND',b''))
