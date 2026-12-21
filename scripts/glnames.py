"""Writes the decompiled renderer again with the names of the OpenGL pointers and wide strings filled in."""
import re, sys
s = open('analysis/decomp/renderer.c').read()
names = {}
for m in re.finditer(r'(_?DAT_[0-9a-f]+)\s*=\s*(?:\([^)]*\))?\s*\(?\*?\(?[^;]{0,60}?s_((?:gl|wgl)[A-Za-z0-9]+)_[0-9a-f]+', s):
    names[m.group(1).lstrip('_')] = m.group(2)
s = re.sub(r'_?(DAT_[0-9a-f]+)', lambda m: names.get(m.group(1), m.group(0)), s)
open('analysis/decomp/renderer_named.c', 'w').write(s)
