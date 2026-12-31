"""callers.py ADDRESS...: every call to a function, and every place its address is stored. The others import the module table from here"""
import os,struct,sys
b=open(os.environ['ECHO_STOCK'],'rb').read()
BASE=0x03050000-0x200
mods=[]
for k in range(0,160):
    e=struct.unpack_from('<8I',b,0x208+32*k)
    if not (0x3000000<=e[0]<0x3200000 and 0x3000000<=e[1]<0x3200000 and e[2]<0x40000): break
    mods.append((k,e[0]-BASE,e[1],e[2]))
mods.append((99,0x958cc,0x307eb90,0x2ee8))   # the Bluetooth screen: not in the table
def bl(h1,h2,pc):
    if h1&0xF800!=0xF000 or h2&0xC000 not in(0xC000,0x8000) or not(h2&0x1000): return None
    S=(h1>>10)&1;J1=(h2>>13)&1;J2=(h2>>11)&1;I1=1-(J1^S);I2=1-(J2^S)
    o=(S<<24)|(I1<<23)|(I2<<22)|((h1&0x3ff)<<12)|((h2&0x7ff)<<1)
    if S:o-=1<<25
    return pc+4+o
if __name__=='__main__':
    t=[int(x,16) for x in sys.argv[1:]]
    for k,off,run,sz in mods:
        for i in range(0,sz-3,2):
            h1,h2=struct.unpack_from('<HH',b,off+i)
            d=bl(h1,h2,run+i)
            if d in t: print('mod %d file %x run %x -> %x'%(k,off+i,run+i,d))
        for i in range(0,sz-3,4):
            v=struct.unpack_from('<I',b,off+i)[0]
            if v&~1 in t and v&1: print('mod %d literal file %x run %x = %x'%(k,off+i,run+i,v))
