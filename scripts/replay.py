# replay.py <snap.bin> <elf> [--frames n] [--tree function] [--top n] [--cache]: where the time goes on the Vita's processor.
# Runs the main thread of the port from a snapshot (the command "snap" of a test script, src/port/snapshot.cpp) in Unicorn until
# n frames have been handed to the GPU, with the system's functions answered here and the game's files read from --data (never
# written). Every block of instructions costs what a9.py says; loadtime.c adds that up per function, alone and with its callees.
# --cache 25,110,120,6,100 adds a simple model of the processor's caches. Waiting for the memory card is not part of it.
import argparse, pickle, bisect, collections, ctypes as C, os, re, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from unicorn import *
from unicorn.arm_const import *
from unicorn import arm_const
from unicorn.unicorn_py3.unicorn import uclib
import a9
ROOT = os.path.dirname(HERE)
P = argparse.ArgumentParser(); P.add_argument('snap'); P.add_argument('elf'); P.add_argument('--data', default=ROOT + '/emu/portable/fs/ux0/data/ExtremeRacers')
P.add_argument('--top', type=int, default=50); P.add_argument('--tree', default='', help='print what this function calls, as a tree')
P.add_argument('--depth', type=int, default=4); P.add_argument('--least', type=float, default=1.0, help='smallest share in the tree, percent')
P.add_argument('--cache', default='', help='with caches: cycles for the second level, the memory, uncached reads and writes, percent left after prefetching (25,110,120,6,100)'); P.add_argument('--frames', type=int, default=1); P.add_argument('--skip', type=int, default=0, help='start counting after this many frames')
P.add_argument('--draws', type=int, default=0, help='stop at the first frame with at least this many draws, after --frames')
P.add_argument('--limit', type=int, default=300); P.add_argument('--files', action='store_true', help='list the files in the order they are read')
P.add_argument('--save', default='', help='keep the numbers in this file; "replay.py <file> report" prints them again')
P.add_argument('--probe', default='', help='a Python file run before the start, to look at calls with on(function, callback)')
P.add_argument('--alignment', action='store_true', help='report the accesses that the processor of the Vita does not allow: vldr, ldrd, ldm ... at addresses that are no multiple of four, vld1 and vst1 at others than they ask for')
P.add_argument('--clock', type=int, default=0, help='let the clock go on by this many microseconds each time it is read, instead of with the instructions')
P.add_argument('--display', type=float, default=0, help='60 frames per second: the clock goes on to the next picture after each frame. The value says how much slower the console is than a9.py (1.6)')
P.add_argument('--long', type=int, default=0, help='what the longest frames do more than others: this many of them')
P.add_argument('--out', default='', help='write the guest memory at the end to this file'); A = P.parse_args()

def report(R):
    T, own, whole, count, names = (R[k] for k in ('T', 'own', 'whole', 'count', 'names')); ms = lambda c: c / 16 / 444e3
    print('%8s %8s %9s  function' % ('own ms', 'all ms', 'calls'))
    for i in sorted(range(len(own)), key=lambda i: -own[i])[:A.top]: print('%8.1f %8.1f %9d  %s' % (ms(own[i]), ms(whole[i]), count[i], names[i]))
    callees = collections.defaultdict(list); callers = collections.defaultdict(list)
    for a, b, k, c in R['edges']: callees[a].append((c, k, b)); callers[b].append((c, k, a))
    def tree(i, depth, path):
        for c, k, b in sorted(callees[i], reverse=True):
            if c < T * A.least / 100 or b in path: continue
            print('%s%7.0f ms (own %4.0f) %8d x %s' % ('  ' * len(path), ms(c), ms(own[b]), k, names[b]))
            if depth > 1: tree(b, depth - 1, path + [b])
    for want in [w for w in A.tree.split(',') if w]:
        for i, n in enumerate(names):
            if want in (n, n.split(' ')[0], n.split(':')[-1].split(' ')[0]): print('--- %s: %.0f ms (own %.0f), %d calls; called by %s' % (n, ms(whole[i]), ms(own[i]), count[i], ', '.join('%s (%d, %.0f ms)' % (names[a], k, ms(c)) for c, k, a in sorted(callers[i], reverse=True)[:6]))); tree(i, A.depth, [i])
if A.elf == 'report': report(pickle.load(open(A.snap, 'rb'))); sys.exit()

# ---- The program and its memory ------------------------------------------------------------------------------------------------
f = open(A.snap, 'rb'); H = struct.unpack('<31I', f.read(124)); regs, thread, marker, GUEST = H[:28], H[28], H[29], H[30]
chunks = []
while True:
    b = f.read(8)
    if len(b) < 8: break
    a, n = struct.unpack('<II', b); chunks.append((a, f.read(n)))
SDK = os.environ.get('VITASDK') or ROOT + '/tools/vitasdk'
nm = subprocess.run([SDK + '/bin/arm-vita-eabi-nm', '-n', A.elf], capture_output=True, text=True).stdout
sym = [(int(l.split()[0], 16), l.split()[2], l.split()[1]) for l in nm.splitlines() if len(l.split()) == 3]
address = {n: a for a, n, t in sym}; slide = (marker & ~1) - (address['_ZN4port8snapshotEPKc'] & ~1)
code = sorted((a & ~1, n) for a, n, t in sym if t in 'tTwW' and not n.startswith('$')); starts = [a for a, n in code]
base, end = starts[0] + slide, starts[-1] + slide + 64
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB); uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A9)
mapped = set()
def need(a, n):
    for p in range(a >> 16, (a + n - 1 >> 16) + 1):
        if p not in mapped: uc.mem_map(p << 16, 0x10000); mapped.add(p)
# The program, its heap, the stack and the guest's memory, and room for what the port allocates: two pieces, as many small ones are slow.
for first, last in ((0x81000000, 0x92000000), (0x60000000, 0x78000000)):
    uc.mem_map(first, last - first); mapped.update(range(first >> 16, last >> 16))
for a, d in chunks: need(a, len(d)); uc.mem_write(a, d)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | 0xf << 20); uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
for i in range(8): uc.reg_write(UC_ARM_REG_R4 + i, regs[i])
uc.reg_write(UC_ARM_REG_SP, regs[8]); uc.reg_write(UC_ARM_REG_LR, regs[9]); uc.reg_write(UC_ARM_REG_R0, 1)
for i in range(8): uc.reg_write(UC_ARM_REG_D8 + i, regs[10 + 2 * i] | regs[11 + 2 * i] << 32)
uc.reg_write(UC_ARM_REG_FPSCR, regs[26] & 0x03ffffff); uc.reg_write(UC_ARM_REG_C13_C0_3, regs[27])
word = lambda a: struct.unpack('<I', uc.mem_read(a, 4))[0]
put = lambda a, v: uc.mem_write(a, struct.pack('<I', v & 0xffffffff))
def text(a):
    out = b''
    while b'\0' not in out: out += bytes(uc.mem_read(a + len(out), 64))
    return out.split(b'\0')[0].decode('latin-1')

# ---- The system -----------------------------------------------------------------------------------------------------------------
stubs = {a & ~1: n for a, n, t in sym if n.startswith('sce')}
calls = collections.Counter(); files = {}; order = []; read_bytes = [0, 0]; nextId = [0x40100000]; blocks = {}; nextBlock = [0x60000000]; faults = collections.Counter()
NotFound, uncached = 0x80010002, []
def host(p):
    p = p.replace('//', '/'); q = p.split('ExtremeRacers', 1)
    return None if len(q) < 2 else os.path.join(A.data, q[1].lstrip('/'))
def opened(i):                              # a file that was open when the snapshot was made: the archive
    if i not in files: files[i] = [open(A.data + '/game/game.pak', 'rb'), 'game.pak']
    return files[i]
def new(): nextId[0] += 1; return nextId[0]
def stat_bytes(s): return struct.pack('<IIq', 0x11ff if os.path.isdir(s) else 0x21ff, 0x10 if os.path.isdir(s) else 0x20, os.path.getsize(s)) + bytes(72)
def r(i): return uc.reg_read(UC_ARM_REG_R0 + i)
def on_stack(i): return word(uc.reg_read(UC_ARM_REG_SP) + 4 * i)
def allocate(name, kind, size):
    at = nextBlock[0]; nextBlock[0] += size + 0xfffff & ~0xfffff; i = new(); blocks[i] = (at, size); need(at, size)
    if 'CDRAM' in kind or 'NC' in kind: uncached.append((at, at + size)); lib.addUncached(at, at + size)
    return i
ticks = [0]; shown = [0, 0]; KINDS = {0x09408060: 'CDRAM', 0x0c208060: 'NC', 0x0c20d060: 'RW', 0x0c80d060: 'PHYCONT'}
def system(n):
    if n == 'sceKernelGetThreadId': return thread
    if n.startswith('sceKernelGetProcessTime'):
        uc.reg_write(UC_ARM_REG_R1, 0); ticks[0] += A.clock; return int(5000000 + (ticks[0] if A.clock else shown[0] + (lib.cyclesNow() - shown[1]) / 16 / 444 * (A.display or 1))) & 0xffffffff
    if n == 'sceIoOpen':
        p = text(r(0)); h = host(p)
        if r(1) & 0x2: return new()             # for writing: nothing is written
        if not h or not os.path.isfile(h): return NotFound
        i = new(); files[i] = [open(h, 'rb'), p]; order.append(p.split('ExtremeRacers/')[-1]); return i
    if n == 'sceIoRead':
        e = opened(r(0))
        if isinstance(e, tuple): return 0x80010015   # a folder
        d = e[0].read(r(2)) if e else b''
        if d: uc.mem_write(r(1), d)
        read_bytes[0] += len(d); read_bytes[1] += 1; return len(d)
    if n in ('sceIoLseek', 'sceIoLseek32'):
        e = opened(r(0)); off, whence = (r(2) | r(3) << 32, on_stack(0)) if n == 'sceIoLseek' else (r(1), r(2))
        bits = 64 if n == 'sceIoLseek' else 32; off -= (off >> (bits - 1)) << bits
        at = e[0].seek(off, whence) if e else 0; uc.reg_write(UC_ARM_REG_R1, 0); return at
    if n == 'sceIoWrite': return r(2)
    if n == 'sceIoClose':
        e = files.pop(r(0), None)
        if isinstance(e, list): e[0].close()
        return 0
    if n == 'sceIoGetstat':
        h = host(text(r(0)))
        if not h or not os.path.exists(h): return NotFound
        uc.mem_write(r(1), stat_bytes(h)); return 0
    if n == 'sceIoGetstatByFd':
        e = opened(r(0)); uc.mem_write(r(1), stat_bytes(e[1] if isinstance(e, tuple) else e[0].name)); return 0
    if n == 'sceIoDopen':
        h = host(text(r(0)))
        if not h or not os.path.isdir(h): return NotFound
        i = new(); files[i] = (iter(sorted(os.listdir(h))), h); return i
    if n == 'sceIoDread':
        name = next(files[r(0)][0], None)
        if name is None: return 0
        uc.mem_write(r(1), stat_bytes(os.path.join(files[r(0)][1], name)) + name.encode()[:255].ljust(256, b'\0')); return 1
    if n == 'sceIoDclose': files.pop(r(0), None); return 0
    if n == 'sceKernelAllocMemBlock': return allocate(text(r(0)), KINDS.get(r(1), '?'), r(2))
    if n == 'sceKernelGetMemBlockBase': put(r(1), blocks[r(0)][0] if r(0) in blocks else 0); return 0
    if n in ('sceKernelCreateThread', 'sceKernelCreateSema', 'sceKernelCreateMutex', 'sceKernelCreateCond'): return new()
    if n == 'sceGxmNotificationWait': put(word(r(0)), word(r(0) + 4)); return 0
    if n == 'sceKernelGetTLSAddr': return 0x5f000000 + 4 * r(0)
    return 0
need(0x5f000000, 0x1000); problem = []
def svc(uc, number, data):
    pc = uc.reg_read(UC_ARM_REG_PC); n = None
    for back in (0, 4, 8):
        if pc - back - slide in stubs: n = stubs[pc - back - slide]; break
    calls[n] += 1
    try: uc.reg_write(UC_ARM_REG_R0, system(n or '?') & 0xffffffff)
    except Exception as e: problem.append((n, repr(e))); uc.emu_stop()
uc.hook_add(UC_HOOK_INTR, svc)
def missing(uc, access, a, size, value, data):
    if len(faults) < 8: strange.append((hex(a), hex(uc.reg_read(UC_ARM_REG_PC) - slide), [lib.frameAt(i) for i in range(5)]))
    faults[a >> 20] += 1; need(a, size); return True
strange = []
uc.hook_add(UC_HOOK_MEM_UNMAPPED, missing)

# ---- Counting -------------------------------------------------------------------------------------------------------------------
so = ROOT + '/port/tmp/loadtime.dylib'; source = HERE + '/loadtime.c'
if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(source): subprocess.run(['clang', '-O2', '-shared', '-o', so, source], check=True)
lib = C.CDLL(so); lib.cyclesNow.restype = C.c_uint64
for q in ('selfCycles', 'inclusiveCycles', 'callCounts'): getattr(lib, q).restype = C.POINTER(C.c_uint64)
halves = end - base >> 1; functionOf = (C.c_uint32 * halves)(); isStart = (C.c_uint8 * halves)()
for i, a in enumerate(starts):
    first, last = a + slide - base >> 1, (starts[i + 1] + slide - base >> 1) if i + 1 < len(starts) else halves
    isStart[first] = 1
    if last > first: functionOf[first:last] = [i + 1] * (last - first)
STRICT = ('vldm', 'vstm', 'ldm', 'stm', 'vldr', 'vstr', 'ldrd', 'strd', 'ldrex', 'strex'); strict = (C.c_uint8 * halves)(); strictBits = (C.c_uint8 * halves)()
def mark(a, size):
    if not uc.reg_read(UC_ARM_REG_CPSR) & 0x20: return      # ARM code: parts of the C library, which know what they do
    for ins in a9.md.disasm(bytes(uc.mem_read(a, size)), a):
        fixed = re.search(r'\[\w+:(0x[0-9a-f]+|\d+)\]', ins.op_str)          # vld1.64 {d16, d17}, [r3:0x40]
        if not fixed and not ins.mnemonic.startswith(STRICT): continue
        memory = [o for o in ins.operands if o.type == 3]; n = ins.reg_name(memory[0].mem.base if memory else ins.operands[0].reg).upper()
        if n == 'PC' or n == 'SP' and not fixed: continue
        strict[ins.address - base >> 1] = getattr(arm_const, 'UC_ARM_REG_' + {'SB': 'R9', 'SL': 'R10', 'FP': 'R11', 'IP': 'R12'}.get(n, n))
        strictBits[ins.address - base >> 1] = int(fixed[1], 0) // 8 - 1 if fixed else 3
# What each instruction reads and writes, for the caches.
class Access(C.Structure): _fields_ = [('kind', C.c_uint8), ('shift', C.c_uint8), ('base', C.c_uint8), ('index', C.c_uint8), ('bytes', C.c_uint32), ('offset', C.c_int32)]
accesses = (Access * halves)()
ALIAS = {'SB': 'R9', 'SL': 'R10', 'FP': 'R11', 'IP': 'R12'}
def register(ins, r): n = ins.reg_name(r).upper(); return getattr(arm_const, 'UC_ARM_REG_' + ALIAS.get(n, n))
def wide(ins, r): n = ins.reg_name(r); return 16 if n[0] == 'q' else 8 if n[0] == 'd' else 4
def note(a, size):
    from capstone.arm import ARM_OP_MEM, ARM_OP_IMM, ARM_OP_REG, ARM_SFT_LSL
    if not uc.reg_read(UC_ARM_REG_CPSR) & 0x20: return
    for ins in a9.md.disasm(bytes(uc.mem_read(a, size)), a):
        m = ins.mnemonic.split('.')[0]; o = ins.operands; e = accesses[ins.address - base >> 1]
        if not m.startswith(('ldr', 'str', 'ldm', 'stm', 'push', 'pop', 'vldr', 'vstr', 'vldm', 'vstm', 'vpush', 'vpop', 'vld', 'vst')) or m.startswith(('ldrex', 'strex')): continue
        write = m.startswith(('str', 'stm', 'push', 'vstr', 'vstm', 'vpush', 'vst')); e.kind = 2 if write else 1
        if m in ('push', 'pop', 'vpush', 'vpop', 'push.w', 'pop.w'):
            e.bytes = sum(wide(ins, x.reg) for x in o); e.base = UC_ARM_REG_SP; e.offset = -e.bytes if write else 0; continue
        if m.startswith(('ldm', 'stm', 'vldm', 'vstm')):
            e.bytes = sum(wide(ins, x.reg) for x in o[1:]); e.base = register(ins, o[0].reg); e.offset = -e.bytes if 'db' in m else 0; continue
        at = next((x for x in o if x.type == ARM_OP_MEM), None)
        if at is None: e.kind = 0; continue
        regs = [x for x in o[:o.index(at)] if x.type == ARM_OP_REG]
        e.bytes = (1 if m in ('ldrb', 'ldrsb', 'strb', 'ldrbt', 'strbt') else 2 if m in ('ldrh', 'ldrsh', 'strh') else 8 if m in ('ldrd', 'strd') else 4 if not m.startswith('v') else sum(wide(ins, x.reg) if x.vector_index < 0 else 4 for x in regs)) or 4
        post = o.index(at) + 1 < len(o) and not m.startswith('v')      # [r0], #4 uses the address before
        if ins.reg_name(at.mem.base) == 'pc': e.offset = (ins.address & ~3) + 4 + at.mem.disp
        else: e.base = register(ins, at.mem.base); e.offset = 0 if post else at.mem.disp
        if at.mem.index and not m.startswith('v'): e.index = register(ins, at.mem.index); e.shift = at.shift.value if at.shift.type == ARM_SFT_LSL else 0
def fresh(a, size):
    if A.alignment: mark(a, size)
    if A.cache: note(a, size)
    try: return int((a9.simulate(bytes(uc.mem_read(a, size)), a)[1] + 1) * 16)
    except Exception: return 16
NEW = C.CFUNCTYPE(C.c_uint32, C.c_uint32, C.c_uint32); newBlock = NEW(fresh)
pointer = lambda x: C.cast(x, C.c_void_p)
lib.init(pointer(uclib.uc_reg_read), newBlock, C.c_uint32(base), C.c_uint32(halves), C.c_uint32(len(starts) + 1), functionOf, isStart)
def hook(kind, function):
    h = C.c_size_t(); e = uclib.uc_hook_add(uc._uch, C.byref(h), C.c_int(kind), pointer(function), None, C.c_uint64(1), C.c_uint64(0)); assert not e, e
if A.cache:
    lib.useCaches(*[int(x) for x in A.cache.split(',')])
    lib.useAccesses(accesses); hook(UC_HOOK_CODE, lib.access)
if A.alignment: lib.useStrict(strict, strictBits); hook(UC_HOOK_CODE, lib.instruction)
hook(UC_HOOK_BLOCK, lib.block)
# The end: a frame is handed to the GPU.
seen = []; parts = []
def frame(uc, a, size, data):
    seen.append((lib.cyclesNow() / 16 / 444e3, read_bytes[0], read_bytes[1], len(order), word(r(1) + DRAWS)))
    if A.display:
        now = lib.cyclesNow(); ready = shown[0] + (now - shown[1]) / 16 / 444 * A.display; shown[:] = [(int(ready / 16683) + 1) * 16683, now]
    if A.long: parts.append([C.string_at(getattr(lib, q)(), 8 * (len(starts) + 1)) for q in ('selfCycles', 'inclusiveCycles', 'callCounts')])
    if len(seen) >= A.frames + A.skip and seen[-1][4] >= A.draws: uc.emu_stop()
DRAWS = 24                  # offset of drawCount in pf::render::Frame
ends = [a for a, n in code if 'submitFrame' in n and 'Device' in n and '.' not in n]; assert ends, 'submitFrame'
for a in ends[:1]: uc.hook_add(UC_HOOK_CODE, frame, begin=a + slide, end=a + slide)
plain = subprocess.run([SDK + '/bin/arm-vita-eabi-c++filt'], input='\n'.join(n for a, n in code), capture_output=True, text=True).stdout.split('\n')
def short(i):
    w = code[i][1]; m = re.match(r'^_ZN\d+(game|renderer|gamex86|cgame|ui)\d.*?sub_([0-9a-f]+)E', w)
    if m: return m[1][:5] + ':' + m[2] + (' native' if '6native' in w else '')
    return plain[i].replace('(anonymous namespace)::', '').split('(')[0][:90] or w[:90]
def name(i): return short(i - 1) if i else '(start)'
# For probes: on('462bc0', f) calls f(a) at each call of the game's function, where a(n) is its argument n; gword(x) reads guest memory.
gword = lambda a: word(GUEST + a); gbytes = lambda a, n: bytes(uc.mem_read(GUEST + a, n)); after = []
def on(function, callback):
    # Of a function with a native version, the entry that chooses one is often inlined: look at both versions instead.
    both = [a for i, (a, n) in enumerate(code) if short(i) in (function + ' native', function + '_guest')]
    entries = both or [a for i, (a, n) in enumerate(code) if short(i).split(' ')[0] == function]; assert entries, function
    esp = lambda: word(uc.reg_read(UC_ARM_REG_R1) + ESP)
    for a in entries: uc.hook_add(UC_HOOK_CODE, lambda uc, x, size, data: callback(lambda n: gword(esp() + 4 * n)), begin=a + slide, end=a + slide)
ESP = 16                                        # of esp in x86::CPU
if A.probe: exec(open(A.probe).read(), dict(globals()))
# No other thread waits for the guest's lock, as nearly always (m_preemptWaiters in WinApplication).
def quiet(uc, a, size, data): uc.mem_write(uc.reg_read(UC_ARM_REG_R0) + 40, bytes(4)); uc.hook_del(first[0])
at = next(a for a, n in code if '12yieldContext' in n) + slide; first = [uc.hook_add(UC_HOOK_CODE, quiet, begin=at, end=at)]
t = time.time(); running = [1]
def progress():
    while running:
        time.sleep(10)
        if running: print('  %3.0f s: %.0f ms, %d files, in %s' % (time.time() - t, lib.cyclesNow() / 16 / 444e3, len(order), ' < '.join(name(lib.frameAt(i)) for i in range(4))), file=sys.stderr, flush=True)
import threading; threading.Thread(target=progress, daemon=True).start()
try: uc.emu_start(regs[9] | 1, 0xfffffff0, timeout=A.limit * 1000000)
except UcError as e:
    pc = uc.reg_read(UC_ARM_REG_PC); print('stopped:', e, hex(pc - slide), [i.mnemonic + ' ' + i.op_str for i in a9.md.disasm(bytes(uc.mem_read(pc, 12)), pc)], [hex(uc.reg_read(UC_ARM_REG_R0 + i)) for i in range(13)])
running.clear()
pc = uc.reg_read(UC_ARM_REG_PC); frames = [lib.frameAt(i) for i in range(min(24, lib.depthNow()))]
lib.finish()

# ---- Report ---------------------------------------------------------------------------------------------------------------------
N = len(starts) + 1; U64 = C.POINTER(C.c_uint64)
for q in ('selfCycles', 'inclusiveCycles', 'callCounts'): getattr(lib, q).restype = U64
class Edge(C.Structure): _fields_ = [('a', C.c_uint32), ('b', C.c_uint32), ('calls', C.c_uint64), ('cycles', C.c_uint64)]
lib.edgeTable.restype = C.POINTER(Edge); T = lib.cyclesNow()
print('ran %.1f s, ended in %s%s' % (time.time() - t, name(bisect.bisect_right(starts, pc - slide)), ', ' + str(problem) if problem else ''))
if len(seen) < A.frames + A.skip: print('stopped in', ' < '.join(name(i) for i in frames))
for a, pc, fr in strange: print('memory outside the snapshot: %s at %s in %s' % (a, pc, ' < '.join(name(i) for i in fr)))
print('frames (ms, bytes read, reads, files, draws):', [(round(m, 1), b, n, o, d) for m, b, n, o, d in seen][:40])
print('about %.1f ms at 444 MHz%s; %d files, %.1f MB read in %d reads' % (T / 16 / 444e3, '' if A.cache else ', with warm caches', len(order), read_bytes[0] / 1e6, read_bytes[1]))
print('system calls', dict(calls.most_common(14)), 'memory outside the snapshot', {hex(k << 20): v for k, v in faults.items()})
if A.cache:
    c = (C.c_uint64 * 6)(); lib.cacheCounts(c); print('cache misses: data %.1f M, instructions %.1f M, second level %.1f M; uncached reads %.2f M, writes %.2f M; waiting for instructions %.0f ms' % (c[0] / 1e6, c[1] / 1e6, c[2] / 1e6, c[3] / 1e6, c[4] / 1e6, c[5] / 444e3))
if A.alignment:
    lib.wrongOf.restype = lib.checkedAddresses.restype = C.c_uint64
    print('%d accesses that want a multiple of four, or of eight and more (%d of the places), by %d instructions; %d of these go wrong' % (lib.checkedAddresses(), sum(1 for x in strictBits if x > 3), sum(1 for x in strict if x), lib.wrongCount()))
    for i in range(lib.wrongCount()):
        a, v, n = (lib.wrongOf(i, k) for k in range(3)); ins = next(a9.md.disasm(bytes(uc.mem_read(a, 4)), a))
        print('%9d times %08x in %s: %s %s, first at %08x' % (n, a - slide, name(bisect.bisect_right(starts, a - slide)), ins.mnemonic, ins.op_str, v))
if A.files: print('\n'.join(order))
if A.long:                                     # frame by frame: times, then the functions of the longest ones with more time than in the middle one
    import array, statistics
    each = [seen[i][0] - seen[i - 1][0] for i in range(1, len(seen))]; ranked = sorted(each); part = lambda q: ranked[min(len(ranked) - 1, int(q * len(ranked)))]
    print('%d frames: half below %.1f ms, 9 of 10 below %.1f, 99 of 100 below %.1f, longest %.1f' % (len(each), part(.5), part(.9), part(.99), ranked[-1]))
    print('each:', ' '.join('%.1f' % x for x in each))
    data = [[array.array('Q', b) for b in p] for p in parts]; middle = min(range(len(each)), key=lambda i: abs(each[i] - part(.5)))
    change = lambda i, k: [b - a for a, b in zip(data[i][k], data[i + 1][k])]; usual = [change(middle, k) for k in (0, 1, 2)]
    for i in sorted(range(len(each)), key=lambda i: -each[i])[:A.long]:
        own, whole, count = (change(i, k) for k in (0, 1, 2)); print('frame %d: %.1f ms, %d draws, %d bytes read' % (i + 1, each[i], seen[i + 1][4], seen[i + 1][1] - seen[i][1]))
        for j in sorted(range(len(own)), key=lambda j: usual[1][j] - whole[j])[:A.top]: print('    more %6.2f ms (own %6.2f, %6d calls)  %s' % ((whole[j] - usual[1][j]) / 16 / 444e3, (own[j] - usual[0][j]) / 16 / 444e3, count[j] - usual[2][j], name(j)))
if A.out:                                      # from the guest's address 0 on
    first, last = GUEST + 0x400000, max(a + len(d) for a, d in chunks) + 0x100000
    open(A.out, 'wb').write(bytes(first - GUEST) + bytes(uc.mem_read(first, last - first)))
result = dict(T=T, own=lib.selfCycles()[0:N], whole=lib.inclusiveCycles()[0:N], count=lib.callCounts()[0:N], names=[name(i) for i in range(N)],
              edges=[(e.a, e.b, e.calls, e.cycles) for e in lib.edgeTable()[0:1 << 18] if e.calls])
if A.save: pickle.dump(result, open(A.save, 'wb'))
report(result)
for f in after: f()
