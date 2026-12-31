"""asm.py MODULE START END: a part of FiiO's code as assembler; asm.py mods: the table of its modules"""
import sys,struct
from callers import mods,b,bl
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
def dis(k,a,e):
    _,off,run,sz=[m for m in mods if m[0]==k][0]
    for i in md.disasm(b[off+a-run:off+e-run],a):
        s=''
        if i.mnemonic.startswith('ldr') and 'pc, #' in i.op_str:
            o=int(i.op_str.split('#')[1].split(']')[0],0); at=((i.address+4)&~3)+o-run+off
            if 0<=at<len(b)-4: s=' ;=%08X'%struct.unpack_from('<I',b,at)[0]
        print('%08x %-7s %s%s'%(i.address,i.mnemonic,i.op_str,s))
if sys.argv[1]=='mods':
    for m in mods: print('%d off %x run %x..%x'%(m[0],m[1],m[2],m[2]+m[3]))
else: dis(int(sys.argv[1]),int(sys.argv[2],16),int(sys.argv[3],16))
