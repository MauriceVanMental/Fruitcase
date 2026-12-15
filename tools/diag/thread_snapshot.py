"""Read-only snapshot of a hung process: per thread RIP + heuristic return addresses on the stack
that point into interesting modules. Usage: python -I stacks.py <pid> [module-substring ...]"""
import ctypes as C, ctypes.wintypes as W, sys, struct
k=C.WinDLL('kernel32',use_last_error=True); p=C.WinDLL('psapi')
pid=int(sys.argv[1]); keys=[s.lower() for s in sys.argv[2:]] or ['fruitcase','harmor','sytrus','flengine']
hp=k.OpenProcess(0x0410,False,pid)
if not hp: sys.exit('OpenProcess failed %d'%C.get_last_error())
mods=(W.HMODULE*2048)(); need=W.DWORD()
p.EnumProcessModulesEx(hp,mods,C.sizeof(mods),C.byref(need),3)
class MI(C.Structure): _fields_=[('base',C.c_void_p),('size',W.DWORD),('entry',C.c_void_p)]
M=[]
for i in range(need.value//8):
    nm=C.create_unicode_buffer(520); p.GetModuleFileNameExW(hp,C.c_void_p(mods[i]),nm,520)
    mi=MI(); p.GetModuleInformation(hp,C.c_void_p(mods[i]),C.byref(mi),C.sizeof(mi))
    M.append((mi.base or 0,mi.size,nm.value.rsplit(chr(92),1)[-1]))
def where(a):
    for b,s,n in M:
        if b<=a<b+s: return n,a-b
    return None,0
class TE(C.Structure): _fields_=[('sz',W.DWORD),('u',W.DWORD),('tid',W.DWORD),('owner',W.DWORD),('pri',C.c_long),('d',C.c_long),('f',W.DWORD)]
snap=k.CreateToolhelp32Snapshot(4,0); te=TE(); te.sz=C.sizeof(te)
tids=[]
ok=k.Thread32First(snap,C.byref(te))
while ok:
    if te.owner==pid: tids.append(te.tid)
    ok=k.Thread32Next(snap,C.byref(te))
raw=C.create_string_buffer(1232+16); base=(C.addressof(raw)+15)&~15
for n,tid in enumerate(tids):
    ht=k.OpenThread(0x000A,False,tid)  # SUSPEND_RESUME|GET_CONTEXT
    if not ht: continue
    k.SuspendThread(ht)
    C.memset(base,0,1232); C.c_uint32.from_address(base+0x30).value=0x100001
    good=k.GetThreadContext(ht,C.c_void_p(base))
    rip=C.c_uint64.from_address(base+0xF8).value; rsp=C.c_uint64.from_address(base+0x98).value
    stack=C.create_string_buffer(0x8000); rd=C.c_size_t()
    k.ReadProcessMemory(hp,C.c_void_p(rsp),stack,0x8000,C.byref(rd))
    k.ResumeThread(ht); k.CloseHandle(ht)
    if not good: continue
    hits=[]
    for o in range(0,rd.value-7,8):
        a=struct.unpack_from('<Q',stack.raw,o)[0]; m,off=where(a)
        if m and any(s in m.lower() for s in keys): hits.append('%s+0x%x'%(m,off))
    m,off=where(rip)
    if hits or n==0:
        print('thread %d%s rip=%s+0x%x'%(tid,' (first)' if n==0 else '',m,off))
        seen=[]
        for h in hits:
            if h not in seen: seen.append(h)
        for h in seen[:14]: print('    ',h)
