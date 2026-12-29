# SPDX-License-Identifier: GPL-3.0-or-later
# Differential run (pip install unicorn): every entry of the prebuilt routines with the 01.002.001 and the 01.003.001 addresses, same random
# state. Instructions, reads and writes must be equal after translating the addresses. Coverage is partial (printed).
import os,re,struct,random,sys
from unicorn import *
from unicorn.x86_const import *
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../')
def arr(f,s):
    t=open(R+f).read(); return [bytes(map(int,m.split(','))) for m in re.findall(r'\b%s\[\d+\] = \{([^}]*)\}'%s,t)]
OS,NS=0xE086000,0xEAE1DC0
PAIRS=[(OS,NS,0xF00),(0xDC26970,0xDB427B0,64),(0xE7BDD40,0xE6DA3C0,1),(0xE7BEE20,0xE6DB4A0,64),(0xEBBBA94,0xEAD81B4,1),(0x66eae60,0x65f9980,1)]
T3=open(R+'shared/game_build.h').read().split('LPZ_GAME == 1002')[0]
G=lambda k:int(re.search(r'#define %s\s+(0x[0-9a-fA-F]+)'%k,T3)[1],16)
CUT=G('GB_BLOB_CUT'); GAP=G('GB_BLOB_B_RVA')-G('GB_BLOB_A_RVA')-CUT   # the blob's second part lies GAP away from where it would follow the first
CODE=0x50000000; EXT=0x60000000; STK=0x70000000; HEAP=0x1000000000
def tr(v):          # old address -> new address
    for o,n,l in PAIRS:
        if o<=v<o+l: return v-o+n
    return v
def run(code,entry,args,seed,new,n=6000,cut=0):
    rnd=random.Random(seed); u=Uc(UC_ARCH_X86,UC_MODE_64); log=[]; mapped=set()
    def mp(p):
        p&=~0xfff
        if p not in mapped: u.mem_map(p,0x1000); mapped.add(p)
    for k in range(3): mp(CODE+k*0x1000)
    if cut:
        for k in range(-4,6): mp(CODE+k*0x1000)
        u.mem_write(CODE,code[:CUT]); u.mem_write(CODE+CUT+GAP,code[CUT:])
    else: u.mem_write(CODE,code)
    flat=lambda a:a-GAP if cut and CODE+CUT+GAP<=a<CODE+len(code)+GAP else a   # address in the uncut routine
    for k in range(-8,8): mp(STK+k*0x1000)
    mp(EXT); u.mem_write(EXT,b'\x31\xc0\xc3'+b'\xcc'*13+b'\xb8\x01\0\0\0\xc3')
    st=bytearray(0xF00)
    # plausible state: pointers into heap or ext code, small ints elsewhere
    for i in range(0,0xF00,8):
        c=rnd.random()
        st[i:i+8]=struct.pack('<Q',0) if c<.35 else struct.pack('<II',rnd.randrange(8),rnd.randrange(8)) if c<.7 else struct.pack('<Q',HEAP+rnd.randrange(0x10000)*16) if c<.9 else struct.pack('<Q',rnd.getrandbits(64))
    for i in range(1,8): st[i*8:i*8+8]=struct.pack('<Q',EXT)
    st[0:8]=struct.pack('<Q',0x38304C4F4E454D4D)
    if seed%2:
        for q,v in ((112,5),(116,0),(120,rnd.randrange(3))): st[q:q+4]=struct.pack('<I',v)
    for o,nn,l in PAIRS:
        a=nn if new else o; b=bytes(st) if o==OS else bytes(rnd.randrange(256) for _ in range(l))
        for q in range(a&~0xfff,a+l,0x1000): mp(q)
        if o==0xEBBBA94: b=bytes([rnd.choice((24,28))])
        if o==0x66eae60: b=b'\xc3'
        u.mem_write(a,b)
    def unm(uc,acc,addr,size,val,_):
        if addr>=0x8000000000000 or addr<0x1000: return False
        mp(addr); mp(addr+size-1); return True
    u.hook_add(UC_HOOK_MEM_READ_UNMAPPED|UC_HOOK_MEM_WRITE_UNMAPPED,unm)
    cnt=[0]
    def code_h(uc,a,s,_):
        cnt[0]+=1
        log.append(('x',flat(a) if new else tr(a)))
        b=bytes(uc.mem_read(a,min(s,3)))
        if b[:2]==b'\x0f\x31': uc.reg_write(UC_X86_REG_RAX,cnt[0]*977); uc.reg_write(UC_X86_REG_RDX,0); uc.reg_write(UC_X86_REG_RIP,a+2)
    u.hook_add(UC_HOOK_CODE,code_h)
    def mem_h(uc,acc,addr,size,val,_):
        a=addr if new else tr(addr); v=val&((1<<(8*size))-1) if acc==UC_MEM_WRITE else None
        if v is not None and not new: v=tr(v)
        if v is not None and new: v=flat(v)
        log.append(('w' if v is not None else 'r',a,size,v))
    u.hook_add(UC_HOOK_MEM_READ|UC_HOOK_MEM_WRITE,mem_h)
    sp=STK; u.mem_write(sp,struct.pack('<Q',EXT+0x100)); u.reg_write(UC_X86_REG_RSP,sp)
    for r,v in zip((UC_X86_REG_RDI,UC_X86_REG_RSI,UC_X86_REG_RDX,UC_X86_REG_RCX,UC_X86_REG_R8,UC_X86_REG_R9),args(rnd,new)): u.reg_write(r,v)
    err=None
    try: u.emu_start(CODE+entry+(GAP if cut and entry>=CUT else 0),EXT+0x100,count=n)
    except UcError as e: err=str(e)
    return log,err
def norm(v): return v
def args(rnd,new):
    S=NS if new else OS
    c=[S,HEAP+rnd.randrange(64)*64,rnd.randrange(3),rnd.randrange(4),rnd.randrange(100000),rnd.randrange(8)]
    if rnd.random()<.5: c[0]=HEAP
    if rnd.random()<.5: c[0],c[2]=rnd.randrange(3),HEAP+0x4000
    return c
off={}
for f in('blob','sub','sub0','taa'):
    off[f]=[0]+[int(x,16) for x in re.findall(r'_OFF \(?(0x[0-9a-f]+|\d+)',open(R+f'mihawk/{f}_off.h').read()) ]
ok=True
for f,s in(('blob','BLOB'),('sub','SUB'),('sub0','SUB0'),('taa','TAA_BLOB')):
    a=arr(f'mihawk/{f}_bin.h',s)[0]; b=arr(f'mihawk/{f}_bin_1003.h',s)[0]
    for e in off[f]:
        cov=set(); bad=0; accG=set(); N=int(sys.argv[1]) if len(sys.argv)>1 else 40
        for sd in range(N):
            la,ea=run(a,e,args,sd,False); lb,eb=run(b,e,args,sd,True,cut=f=='blob')
            if la!=lb or ea!=eb:
                bad+=1
                if bad==1:
                    k=next((i for i,(x,y) in enumerate(zip(la,lb)) if x!=y),None); print('  diff seed',sd,'at',k,la[k-1:k+1] if k is not None else (len(la),ea),lb[k-1:k+1] if k is not None else (len(lb),eb))
            cov|={x[1] for x in la if x[0]=='x' and x[1]<EXT}; accG|={x[1] for x in la if x[0]!='x' and any(n<=x[1]<n+l for o,n,l in PAIRS[1:])}
        ok&=not bad; print(f,hex(e),'runs',N,'different',bad,'instructions covered',len(cov),'globals touched',sorted(map(hex,accG))[:14])
# every call across the cut, one by one: same target as in the uncut routine
a,b=arr('mihawk/blob_bin.h','BLOB')[0],arr('mihawk/blob_bin_1003.h','BLOB')[0]; n=0
for p in range(CUT-4):
    d0,d1=(struct.unpack_from('<i',x,p+1)[0] for x in(a,b))
    if a[p]==0xe8 and CUT<=p+5+d0<len(a) and d1!=d0: assert d1==d0+GAP,hex(p); n+=1
print('calls across the cut',n); ok&=n==11
print('ALL EQUAL' if ok else 'DIFFERENCES'); sys.exit(not ok)
