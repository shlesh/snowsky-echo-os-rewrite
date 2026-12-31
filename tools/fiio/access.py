"""access.py LO-HI...: every read or write of an address in RAM"""
# every byte/half/word access whose base register came from a literal: effective address in the wanted set
import sys,re,struct
from callers import mods,b
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
want=[tuple(int(x,16) for x in a.split('-')) if '-' in a else (int(a,16),int(a,16)) for a in sys.argv[1:]]
seen=set()
for k,off,run,sz in mods:
    if (off,run) in seen: continue
    seen.add((off,run)); R={}
    for i in md.disasm(b[off:off+sz],run):
        o,m=i.op_str,i.mnemonic
        x=re.match(r'(\w+), \[pc, #(0x[0-9a-f]+|\d+)\]',o)
        if m.startswith('ldr') and x:
            at=((i.address+4)&~3)+int(x[2],0)-run+off
            R[x[1]]=struct.unpack_from('<I',b,at)[0] if 0<=at<len(b)-4 else None; continue
        x=re.match(r'(\w+)(?:, (\w+))?, \[(\w+)(?:, #(-?0x[0-9a-f]+|-?\d+))?\]',o)
        if x and m.startswith(('ldr','str')):
            v=R.get(x[3])
            if v is not None:
                a=v+int(x[4] or '0',0)
                if any(l<=a<=h for l,h in want): print('m%-2d %08x %-8s %-24s @%08X'%(k,i.address,m,o,a))
            if m.startswith('ldr'):
                R[x[1]]=None
                if x[2]: R[x[2]]=None
            continue
        x=re.match(r'(\w+), (\w+), #(0x[0-9a-f]+|\d+)$',o)
        if x and m.startswith(('add','sub')):
            v=R.get(x[2]); R[x[1]]=None if v is None else v+(int(x[3],0) if m[0]=='a' else -int(x[3],0)); continue
        x=re.match(r'(\w+), #(0x[0-9a-f]+|\d+)$',o)
        if x and m.startswith('add') and x[1]!='sp' and not m.startswith('adr'):
            v=R.get(x[1]); R[x[1]]=None if v is None else v+int(x[2],0); continue
        if x and m.startswith('sub'):
            v=R.get(x[1]); R[x[1]]=None if v is None else v-int(x[2],0); continue
        if x and m.startswith('mov'): R[x[1]]=int(x[2],0); continue
        x=re.match(r'(\w+), (\w+)$',o)
        if x and m in('mov','movs','mov.w'): R[x[1]]=R.get(x[2]); continue
        if m in('bl','blx'):
            for r in('r0','r1','r2','r3','ip','lr'): R[r]=None
            continue
        if ',' in o and not m.startswith(('str','cmp','cb','tst','push','b.','beq','bne')): R[o.split(',')[0]]=None
