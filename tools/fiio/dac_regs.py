"""Every register written to the sound chips; dac_regs.py ADDRESS...: every call of another function with its first two values"""
import struct,sys
from callers import mods,b
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
W={0x306116c:'wr',}
if len(sys.argv)>1: W={int(x,16):x for x in sys.argv[1:]}
seen=set()
for k,off,run,sz in mods:
    if (off,run) in seen: continue
    seen.add((off,run))
    r={}; out=[]
    for i in md.disasm(b[off:off+sz],run):
        o=i.op_str
        if i.mnemonic in('movs','mov.w','movw','mov') and ', #' in o:
            r[o.split(',')[0]]=int(o.split('#')[1],0)
        elif i.mnemonic.startswith('ldr') and 'pc, #' in o:
            x=int(o.split('#')[1].split(']')[0],0); at=((i.address+4)&~3)+x-run+off
            r[o.split(',')[0]]=struct.unpack_from('<I',b,at)[0] if 0<=at<len(b)-4 else None
        elif i.mnemonic=='mov' and ',' in o:
            d,s=[x.strip() for x in o.split(',')]; r[d]=r.get(s)
        elif i.mnemonic in('bl','b.w') and o.startswith('#') and int(o[1:],0) in W:
            f=lambda v:'?' if v is None else '%X'%v
            out.append('%08x %s %s=%s'%(i.address,W[int(o[1:],0)],f(r.get('r0')),f(r.get('r1')))); r['r0']=r['r1']=None
        elif ',' in o and not i.mnemonic.startswith(('str','cmp','cb','b','push','tst')): r[o.split(',')[0]]=None
    if out: print('== module',k); print('\n'.join(out))
