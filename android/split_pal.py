"""Split the translator's large PAL overlays without changing code or registration order."""
from pathlib import Path
import re
import sys

def split(source, output):
    # Each function group includes a resume entry and a public wrapper. The
    # original per-profile registry needs to see every resume entry by name.
    text = re.sub(rb'^static (void fn_\w+__resume\()', rb'\1', source.read_bytes(), flags=re.M)
    boundaries = [m.start() for m in re.finditer(rb'^void fn_\w+__resume\([^\n]+\) \{$', text, re.M)]
    table = text.index(b'\nnamespace {\n')
    if not boundaries or table < boundaries[-1]:
        raise ValueError('unrecognized overlay translation')
    header = text[:boundaries[0]]
    if header.count(b'__resume(') != len(boundaries):
        raise ValueError('resume declaration count mismatch')
    # Floating-point specializations precede some resume bodies. Cut only
    # after a complete exported wrapper, keeping these static helpers local.
    wrappers = [m.end() for m in re.finditer(rb'^void fn_\w+\(Ctx& c, Memory& m\) \{[^\n]+\}\n', text, re.M)]
    if len(wrappers) != len(boundaries):
        raise ValueError('wrapper count mismatch')
    directory = output / source.stem
    directory.mkdir(parents=True, exist_ok=True)
    def emit(name, data):
        path = directory / name
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)
        if name.endswith('.cpp'):
            print(path.as_posix())
    emit('declarations.inc', header)
    include = b'#include "declarations.inc"\n'
    start = boundaries[0]
    for stop in wrappers[:-1] + [table]:
        if stop == table or stop - start >= 2 * 1024 * 1024:
            emit(f'part_{start:09d}.cpp', include + text[start:stop] + b'\n} // namespace dream::gen\n')
            start = stop
    emit('registry.cpp', include + text[table:])

if __name__ == '__main__':
    split(Path(sys.argv[1]), Path(sys.argv[2]))
