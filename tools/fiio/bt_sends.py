"""Every message sent to the Bluetooth module"""
import struct,sys,re
from callers import mods,b,bl
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
W=(0x30675c6,0x30675aa,0x30512a0,0x30675f8)
for k,off,run,sz in mods:
    regs={};names={}
    for i in md.disasm(b[off:off+sz],run):
        m=re.match(r'(r\d+|sb|sl|fp|ip), #(0x[0-9a-f]+|\d+)$',i.op_str)
        if i.mnemonic in('movs','mov.w','movw','mov') and m: regs[m[1]]=int(m[2],0)
        elif i.mnemonic in('mov','movs') and re.match(r'\w+, \w+$',i.op_str):
            a,c=i.op_str.split(', '); regs[a]=regs.get(c)
        elif i.mnemonic=='bl':
            d=int(i.op_str[1:],16)
            if d in W: print("m%-2d %08x -> %07x r0=%s r1=%s"%(k,i.address,d,hex(regs.get("r0")) if regs.get("r0") is not None else None,hex(regs.get("r1")) if regs.get("r1") is not None else None))
            for r in('r0','r1','r2','r3'): regs[r]=None
        elif i.mnemonic[0]=='b' and i.mnemonic not in('bic','bics','bfi','bfc') : pass
        elif ',' in i.op_str and i.mnemonic[:3] not in('str','cmp','tst'):
            regs[i.op_str.split(',')[0]]=None
