# probe for replay.py: the functions whose addresses are in $GUEST run translated, although they have a native version (check_native.sh)
import os
for f in os.environ.get('GUEST', '').split():
    end = 'EPN5win3214WinApplicationERN3x863CPUE'
    native = [a for a, n in code if n.startswith('_ZN') and '6native' in n and n.endswith('sub_' + f + end)]; guest = [a for a, n in code if n.startswith('_ZN') and n.endswith('sub_' + f + '_guest' + end)]
    assert len(native) == 1 and len(guest) == 1, (f, native, guest)
    o = guest[0] - (native[0] + 4); s = int(o < 0); bit = lambda n: o >> n & 1
    uc.mem_write(native[0] + slide, struct.pack('<HH', 0xf000 | s << 10 | (o >> 12 & 0x3ff), 0x9000 | (1 - (bit(23) ^ s)) << 13 | (1 - (bit(22) ^ s)) << 11 | (o >> 1 & 0x7ff)))
    print('redirected', f)
