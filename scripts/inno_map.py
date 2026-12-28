import hashlib, lzma, os, struct, sys, zlib

FILES = ['game.exe', 'rendererx86.dll', 'game/autoexec.cfg', 'game/cgamex86.dll', 'game/gamex86.dll', 'game/uix86.dll',
         'game/engine_sounds/engine.wav', 'game/game.pak']
VERSION = b'Inno Setup Setup Data (5.5.7)'


def block(d, pos):
    crc, stored, compressed = struct.unpack_from('<IIB', d, pos)
    if zlib.crc32(d[pos + 4:pos + 9]) != crc:
        sys.exit('bad block header at %#x' % pos)
    pos += 9
    raw, end = bytearray(), pos + stored
    while pos < end:
        n = min(4096, end - pos - 4)
        if zlib.crc32(d[pos + 4:pos + 4 + n]) != struct.unpack_from('<I', d, pos)[0]:
            sys.exit('bad block at %#x' % pos)
        raw += d[pos + 4:pos + 4 + n]
        pos += 4 + n
    if not compressed:
        return bytes(raw), pos
    p = raw[0]
    lzma1 = {'id': lzma.FILTER_LZMA1, 'dict_size': struct.unpack_from('<I', raw, 1)[0], 'lc': p % 9, 'lp': p // 9 % 5, 'pb': p // 45}
    return lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[lzma1]).decompress(bytes(raw[5:])), pos


def main():
    if len(sys.argv) != 3:
        sys.exit('inno_map.py <extreme_racers.exe> <the game, as innoextract unpacks it>')
    exe, game = sys.argv[1:3]
    d = open(exe, 'rb').read()
    table = d.find(b'rDlPtS')
    setup0, setup1 = struct.unpack_from('<II', d, table + 32)
    if not d.startswith(VERSION, setup0):
        sys.exit('not an installer of Inno Setup 5.5.7')
    headers, pos = block(d, setup0 + 64)
    locations, _ = block(d, pos)
    print('const uint64_t InstallerSize = %d;' % len(d))
    print('const char InstallerSha256[] = "%s";' % hashlib.sha256(d).hexdigest())
    print('const uint32_t SetupData = %#x, FileData = %#x;' % (setup0, setup1))
    print('const Packed Files[] =\n{')
    for name in FILES:
        real = open(os.path.join(game, name), 'rb').read()
        at = locations.find(hashlib.sha1(real).digest())
        if at < 36:
            sys.exit(name + ' is not in the installer')
        first, last, chunk, offset, size, packed = struct.unpack_from('<IIIQQQ', locations, at - 36)
        flags = locations[at + 36]
        if (first, last, offset, size) != (0, 0, 0, len(real)) or not flags & 0x80 or flags & 0x40:
            sys.exit(name + ': not a compressed file of its own')
        print('    { "%s", %#x, %d, %d, %s, "%s" },' % (name, chunk, packed, size, 'true' if flags & 0x10 else 'false',
                                                       hashlib.sha256(real).hexdigest()))
    print('};')


main()
