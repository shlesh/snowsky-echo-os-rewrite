"""lit.py VALUE [N]: every place that loads VALUE from a literal pool, with the N instructions after it"""
import sys,struct
from callers import mods,b
from capstone import *
md=Cs(CS_ARCH_ARM,CS_MODE_THUMB|CS_MODE_MCLASS); md.skipdata=True
want=int(sys.argv[1],16); n=int(sys.argv[2]) if len(sys.argv)>2 else 6
seen=set()
for m in mods:
    k,off,run,sz=m
    code=b[off:off+sz]
    for at in range(0,sz-2,2):
        h=struct.unpack_from('<H',code,at)[0]
        if h>>11==9: tgt=((at+run+4)&~3)+(h&255)*4-run
        elif h==0xF8DF and at+4<=sz: tgt=((at+run+4)&~3)+(struct.unpack_from('<H',code,at+2)[0]&0xFFF)-run
        else: continue
        if 0<=tgt<=sz-4 and struct.unpack_from('<I',code,tgt)[0]==want and (k,at+run) not in seen:
            seen.add((k,at+run))
            print('-- module %d'%k)
            for j,i in enumerate(md.disasm(code[at:at+n*4],at+run)):
                if j>=n: break
                s=''
                if i.mnemonic.startswith('ldr') and 'pc, #' in i.op_str:
                    o=int(i.op_str.split('#')[1].split(']')[0],0); a=((i.address+4)&~3)+o-run
                    if 0<=a<=sz-4: s=' ;=%08X'%struct.unpack_from('<I',code,a)[0]
                print('%08x %-7s %s%s'%(i.address,i.mnemonic,i.op_str,s))
