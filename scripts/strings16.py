"""Lists UTF-16LE and ASCII strings of a PE file with their virtual addresses: strings16.py <file> [min length]"""
import re, struct, sys
d = open(sys.argv[1], 'rb').read(); n = int(sys.argv[2]) if len(sys.argv) > 2 else 4
u32 = lambda o: struct.unpack_from('<I', d, o)[0]; u16 = lambda o: struct.unpack_from('<H', d, o)[0]
pe = u32(60); opt = pe + 24; base = u32(opt + 28)
sec = [struct.unpack_from('<IIII', d, opt + u16(pe + 20) + 40 * i + 8) for i in range(u16(pe + 6))]
def va(o):
    for vs, v, rs, raw in sec:
        if raw <= o < raw + rs: return base + v + o - raw
    return 0
out = [(m.start(), 'W', m.group().decode('utf-16le')) for m in re.finditer(rb'(?:[\t\n\r\x20-\x7e]\x00){%d,}' % n, d)]
out += [(m.start(), 'A', m.group().decode()) for m in re.finditer(rb'[\t\n\r\x20-\x7e]{%d,}' % max(n, 6), d) if va(m.start()) >= base + sec[1][1]]
for o, k, s in sorted(out): print('%08x %s %s' % (va(o), k, s.replace('\n', '\\n').replace('\r', '')))
