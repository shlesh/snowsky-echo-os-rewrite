"""Every change of a pin (level, direction, function, pull) and who makes it"""
# pin writes made by tail calls (b.w) and direct writes to GPIO/GRF registers
import struct,re
from callers import mods,b
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
F={0x305639e:'level',0x3056364:'dir',0x30527d4:'mux',0x306167c:'306167c'}
seen=set(); allc={}
for k,off,run,sz in mods:
    if (off,run) in seen: continue
    seen.add((off,run)); R={}
    for i in md.disasm(b[off:off+sz],run):
        o=i.op_str; m=re.match(r'(r\d+|sb|sl|fp|ip), #(0x[0-9a-f]+|\d+)$',o)
        if i.mnemonic in('movs','mov.w','movw','mov') and m: R[m[1]]=int(m[2],0)
        elif i.mnemonic in('mov','movs') and re.match(r'\w+, \w+$',o): a,c=o.split(', '); R[a]=R.get(c)
        elif i.mnemonic in('bl','b.w') and o.startswith('#') and int(o[1:],16) in F:
            n=F[int(o[1:],16)]
            t=(n,R.get('r0'),R.get('r1'),R.get('r2')); allc.setdefault(t,[]).append((k,i.address,i.mnemonic))
            if n!='level' or i.mnemonic=='b.w':
                pass
        elif i.mnemonic.startswith('ldr') and 'pc, #' in o:
            R[o.split(',')[0]]=None
for t in sorted(allc,key=str):
    v=allc[t]; tl=[x for x in v if x[2]=='b.w']
    print(t,len(v),'tail:'+','.join('m%d:%x'%(x[0],x[1]) for x in tl) if tl else '', ' '.join('m%d:%x'%(x[0],x[1]) for x in v[:3]))
