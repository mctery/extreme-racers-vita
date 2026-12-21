# memdiff.py <a> <b>: compares two dumps of the guest's memory word by word, as floats where both look like one
import sys, numpy as np
a, b = (np.fromfile(f, dtype='<u4') for f in sys.argv[1:3]); n = min(len(a), len(b)); d = np.nonzero(a[:n] != b[:n])[0]
print(len(d), 'words differ of', n)
x, y = a[d].view('<f4'), b[d].view('<f4')
with np.errstate(all='ignore'):
    close = np.abs(x - y) <= 2e-5 * np.maximum(1, np.maximum(np.abs(x), np.abs(y))); like = lambda v: (v == 0) | ((np.abs(v) > 1e-20) & (np.abs(v) < 1e20)); close &= like(x) & like(y)
print(int(close.sum()), 'of them are floats that differ by less than 1/50000')
rest = d[~close]; runs = []
for w in rest:
    if runs and w - runs[-1][1] <= 64: runs[-1][1] = w; runs[-1][2] += 1
    else: runs.append([w, w, 1])
for s, e, c in sorted(runs, key=lambda r: -r[2])[:25]:
    i = [w for w in rest if s <= w <= e][0]; print('%08x to %08x: %d words, first %08x(%.6g) against %08x(%.6g)' % (s * 4, e * 4, c, a[i], a[i:i+1].view('<f4')[0], b[i], b[i:i+1].view('<f4')[0]))
