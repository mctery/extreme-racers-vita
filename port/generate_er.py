"""Translates the user's own Extreme Racers binaries to C++ with the recompiler of UG1VITA (MIT).

Usage: generate_er.py --module game|renderer|gamex86|cgame|ui --game <folder with game.exe> --out <dir>

The game's bytes are translated as they are: no patches. The four DLLs are all linked for 0x10000000 and are first moved
to addresses of their own, as the Windows loader does (rebase_dll.py).
"""
import argparse, hashlib, os, re, struct, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'recompiler'))
sys.path.insert(0, HERE)
tempfile.tempdir = os.path.join(HERE, 'tmp')
import generate as g
from rebase_dll import rebase

# name: (file, SHA-256, new base or None, entries that data points at but nothing calls)
MODULES = {
    'game':     ('game.exe',             '374cb6347dfd863d01d02951846b1269b30d4ca140090f60a17dd9af268f5646', None,     []),
    'renderer': ('rendererx86.dll',      '0da6a488f9850ee4c9c89d3c5d4dcc3a5fee6e5f47ce6a1cc489f9aa082fe863', 0x560000, []),   # see ENTRIES
    'gamex86':  ('game/gamex86.dll',     '253bf2401c8f6fb89ac2c519df3d76cf5653e3a3aec58f7878fc4bff381510d6', 0x630000, []),
    'cgame':    ('game/cgamex86.dll',    '14b865e4a6e54cc1322faab801795105f5a211dacd276367c846b9b73dee4a36', 0x660000, []),
    'ui':       ('game/uix86.dll',       '92df9f9fa83e8f5311a91c7b3c1b4063f36a0c2b1359e23453a4c2eaa113a5fe', 0x690000, []),
}


# The C runtime's dispatch for functions of two x87 operands (0x587331) is only used by fmod here: the entries of its table.
JUMP_TARGETS = {'renderer': {0x587331: [0x586664, 0x5873e6, 0x58737f, 0x587344, 0x58737d, 0x5873a7]}}

# Functions that are only reached through a table in the data, where their address also reads as text ("g)W").
ENTRIES = {'game': [0x40767b], 'renderer': [0x572967, 0x57342e, 0x579a30, 0x57a6d0]}
# Written natively: console.cpp, input.cpp, opengl.cpp, screen.cpp, surfaces.cpp and the files fast*.cpp in src/port.
NATIVE = {'game': [0x4048b7, 0x40eecb, 0x406b75, 0x4055ea, 0x401aad, 0x401932, 0x40765b],
          'ui': [0x694fa0, 0x69292f, 0x696321, 0x69285b, 0x6928da, 0x696f3b],
          'cgame': [0x661eda, 0x6621b6, 0x661e24, 0x661e41, 0x661e7a, 0x6658da, 0x667166, 0x662f5e, 0x6637ed, 0x663ec9, 0x663975,
                    0x663a6e, 0x66374a, 0x662eeb, 0x667178],
          'renderer': [0x57237d, 0x564981, 0x56ebb7, 0x564e70, 0x564f37, 0x564fc5, 0x564968, 0x565701, 0x56582d, 0x57157e, 0x56cbec, 0x56ec8b, 0x58668d, 0x5859c0, 0x585680, 0x56baec, 0x5750e6, 0x577d10, 0x576a60, 0x5748a1, 0x564c64, 0x56cd66, 0x576652, 0x5720bf, 0x56fb17, 0x56df2f, 0x56e123, 0x56e21d]}


def exports(data):
    """Addresses of the functions a PE file exports: the game finds them by name, so no code or data points at them."""
    pe = struct.unpack_from('<I', data, 60)[0]
    count, optional = struct.unpack_from('<H', data, pe + 6)[0], pe + 24
    base, directory = struct.unpack_from('<I', data, optional + 28)[0], struct.unpack_from('<I', data, optional + 96)[0]
    table = optional + struct.unpack_from('<H', data, pe + 20)[0]
    sections = [struct.unpack_from('<IIII', data, table + 40 * i + 8) for i in range(count)]
    offset = lambda rva: next(raw + rva - va for size, va, size_raw, raw in sections if va <= rva < va + max(size, size_raw))
    if not directory:
        return []
    functions, addresses = (struct.unpack_from('<I', data, offset(directory) + o)[0] for o in (20, 28))
    return sorted(set(base + a for a in struct.unpack_from('<%dI' % functions, data, offset(addresses)) if a))


def seed(entries):
    """The exported functions become starting points of the code search, callable through pointers."""
    discover = g.discover.Discovery.discover
    def seeded(self, extra_entries=()):
        discover(self, list(extra_entries) + entries)
        self.address_taken.update(entries)
    g.discover.Discovery.discover = seeded


def to_library(path, base):
    """The generated application class of a DLL becomes a function that registers it in the running application. Its
    import shims get pseudo-addresses in the DLL's own header page instead of the executable's."""
    s = open(path, encoding='utf-8').read()
    s, n = re.subn(r'Application::Application\(const char\* appName, const std::vector<win32::Section>& sections\)\s*'
                   r':\s*WinApplication\(appName, layout::imageBase, sections\)\s*\{\s*reserveMethods\(\d+\);',
                   'void registerModule(win32::WinApplication& app)\n{', s)
    s, m = re.subn(r'void Application::execute\(\)\s*\{[^}]*\}', '', s)
    assert n == 1 and m == 1, (n, m)
    head, body = s.split('void registerModule(win32::WinApplication& app)', 1)
    body = re.sub(r'(?<![\w.>])(getMemory<|registerMethod\()', r'app.\1', body)
    body = re.sub(r'0x00400([a-f][0-9a-f]{2})\b', lambda m: '0x%08x' % (base + int(m.group(1), 16)), body)
    open(path, 'w', encoding='utf-8').write(head + 'void registerModule(win32::WinApplication& app)' + body)


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--module', required=True, choices=MODULES)
    p.add_argument('--game', required=True)
    p.add_argument('--out', required=True)
    a = p.parse_args()
    name, sha, base, not_indirect = MODULES[a.module]
    data = open(os.path.join(a.game, name), 'rb').read()
    if hashlib.sha256(data).hexdigest() != sha:
        sys.exit('%s is another version of the file' % name)
    stage = os.path.join(HERE, 'tmp', 'bin_' + a.module)
    os.makedirs(stage, exist_ok=True)
    name = os.path.basename(name)
    if base is not None:
        data, n = rebase(data, base)
        print('%s: %d relocations applied for base 0x%x' % (name, n, base))
    open(os.path.join(stage, name), 'wb').write(data)
    g.EXE_NAME, g.EXE_SHA256, g.MODULE = name, hashlib.sha256(data).hexdigest(), a.module
    g.GENERATED_FILE = re.compile(r'^%s(\.[0-9a-f]+)?\.(cpp|h)$|^%s_(layout|inline)\.h$' % (a.module, a.module))
    g.NO_RETURN, g.NATIVE_OVERRIDES, g.PATCHES, g.MUTABLE_CONSTANTS = [], NATIVE.get(a.module, []), [], []
    g.NOT_INDIRECT, g.JUMP_TARGETS, g.SIMD_GATED = not_indirect, JUMP_TARGETS.get(a.module, {}), []
    g.bankcode.write = lambda *x, **k: None      # NFS audio banks only
    seed((exports(data) if base is not None else []) + ENTRIES.get(a.module, []))
    if base is not None:
        write = g.writer.Writer.write
        def patched(self):
            write(self)
            to_library(os.path.join(stage_of(self), a.module + '.cpp'), base)
        def stage_of(w):
            return next(v for v in vars(w).values() if isinstance(v, str) and os.path.isdir(v))
        g.writer.Writer.write = patched
    sys.argv = ['generate.py', '--binaries', stage, '--out', a.out, '--analysis',
                os.path.join(HERE, 'analysis_%s.json' % a.module)]
    g.main()


if __name__ == '__main__':
    main()
