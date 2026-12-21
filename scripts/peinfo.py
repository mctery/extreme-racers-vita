# peinfo.py files...: sections, packing hints and imports of 32-bit PE files. Reads only.
import sys, struct, math, collections
def cstr(d, o): return d[o:d.index(b'\0', o)].decode('latin1')
for path in sys.argv[1:]:
    d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]
    n, = struct.unpack_from('<H', d, pe+6); osz, = struct.unpack_from('<H', d, pe+20)
    opt = pe+24; secs = []
    for i in range(n):
        o = opt+osz+40*i; name = d[o:o+8].rstrip(b'\0').decode('latin1')
        vs, va, rs, rp = struct.unpack_from('<IIII', d, o+8); secs.append((name, va, vs, rp, rs))
    def off(rva):
        for _, va, vs, rp, rs in secs:
            if va <= rva < va+max(vs, rs): return rva-va+rp
    print('==', path.split('/')[-1], 'base %x linker %d.%d' % (struct.unpack_from('<I', d, opt+28)[0], d[opt+2], d[opt+3]))
    for name, va, vs, rp, rs in secs:
        b = d[rp:rp+rs]; c = collections.Counter(b)
        e = -sum(v/len(b)*math.log2(v/len(b)) for v in c.values()) if b else 0
        print('  %-8s virtual %7d raw %7d entropy %.2f' % (name, vs, rs, e))
    irva, = struct.unpack_from('<I', d, opt+96+8); o = off(irva) if irva else None
    while o is not None:
        ilt, _, _, nm, iat = struct.unpack_from('<IIIII', d, o); o += 20
        if not nm: break
        t = off(ilt or iat); names = []
        while True:
            v, = struct.unpack_from('<I', d, t); t += 4
            if not v: break
            names.append('#%d' % (v & 0xffff) if v >> 31 else cstr(d, off(v)+2))
        print('  %s (%d): %s' % (cstr(d, off(nm)), len(names), ' '.join(names)))
