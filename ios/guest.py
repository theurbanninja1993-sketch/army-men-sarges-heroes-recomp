"""Build the USA and English 60 Hz PAL translations locally with Clang, without distributing an Apple SDK."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import subprocess
from fast import geometry, usa_restore

ROOT = Path(__file__).resolve().parents[1]


def headers(inc):
    # Only the guest-facing ABI is needed. Leave the native harness and
    # debugger declarations out of the freestanding compilation.
    runtime = Path('dream/runtime')
    src = ROOT / 'dreamcomp/engine/runtime/include' / runtime
    (inc / runtime / 'sh4').mkdir(parents=True)
    for file in ['memory.h', 'sh4/abi.h', 'sh4/ops.h', 'sh4/ctx.h', 'fenv.h']:
        text = (src / file).read_text()
        if file == 'memory.h':
            text = text[:text.index('class BareMemory final')] + '\n}\n'
        text = '\n'.join(line for line in text.splitlines()
                         if line == '#include <arm_neon.h>' or not line.startswith(('void set_interpret_functions(', '#include <')))
        (inc / runtime / file).write_text(text + '\n')
    (inc / 'algorithm').write_text('''#pragma once
namespace std {
template<class T> constexpr T min(T a, T b) { return b < a ? b : a; }
}
''')
    (inc / 'cstdint').write_text('''#pragma once
#include <stdint.h>
#include <stddef.h>
namespace std {
using ::int8_t; using ::int16_t; using ::int32_t; using ::int64_t;
using ::uint8_t; using ::uint16_t; using ::uint32_t; using ::uint64_t;
using ::size_t;
inline void *memcpy(void *d, const void *s, size_t n) { return __builtin_memcpy(d,s,n); }
inline void *memset(void *d, int v, size_t n) { return __builtin_memset(d,v,n); }
inline float sqrt(float x){return __builtin_sqrtf(x);}
inline double sqrt(double x){return __builtin_sqrt(x);}
inline float fmaf(float x,float y,float z){return __builtin_fmaf(x,y,z);}
template <class F> inline bool isnan(F v){return __builtin_isnan(v);}
}
''')


def split(source, output):
    # Each function group includes a resume entry and a public wrapper. The
    # original per-profile registry needs to see every resume entry by name.
    units = []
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
            units.append(path)
    emit('declarations.inc', header)
    include = b'#include "declarations.inc"\n'
    start = boundaries[0]
    for stop in wrappers[:-1] + [table]:
        if stop == table or stop - start >= 2 * 1024 * 1024:
            emit(f'part_{start:09d}.cpp', include + text[start:stop] + b'\n} // namespace dream::gen\n')
            start = stop
    emit('registry.cpp', include + text[table:])
    return units


def compile_guest(source, output):
    output.mkdir(parents=True, exist_ok=False)
    # These two direct literal loads are visible in the generated code.
    text = (source / 'armymensh.cpp').read_bytes()
    for address in (b'0x0c0f2dd0u', b'0x0c0f319cu'):
        if b'm.read32(' + address + b')' not in text:
            raise ValueError('Rebuild the USA and English 60 Hz PAL translations with current runtime literals')
    headers(output / 'include')
    private = output / 'specialized'
    private.mkdir()
    units = []
    for name in ('armymensh', 'armymensh_pal_probe', 'armymensh_pal_en60', 'armymensh_pal_xfer'):
        primary = source / (name + '.cpp')
        pal = name != 'armymensh'
        text = primary.read_bytes()
        if pal and b'kSig_fn_' not in text:
            raise ValueError('PAL needs full overlay signatures')
        if not pal:
            primary = private / primary.name
            primary.write_text(geometry.specialize(text.decode(), guest_polls=True))
        parts = split(primary, output) if name != 'armymensh_pal_xfer' else [primary]
        parts += sorted(source.glob(name + '_reloc_*.cpp'))
        if not pal:
            restore = source / 'armymensh_reloc_8c000000.cpp'
            patched = private / restore.name
            patched.write_text(usa_restore.specialize(restore.read_text()))
            parts[parts.index(restore)] = patched
        dest = output / 'objects' / name
        dest.mkdir(parents=True)
        for part in parts:
            units.append((part, dest / (part.stem + '.o'), pal))

    def compile_one(job):
        unit, obj, pal = job
        flags = ['-Dregister_functions=register_pal_functions'] if pal else []
        subprocess.run(['clang++', '-target', 'arm64-apple-ios16.0', '-ffreestanding',
                        '-nostdinc++', '-std=c++20', '-O1' if pal else '-O2',
                        '-DDREAM_GUEST_RETURNS', '-DDREAM_RAM_PAGES', '-DDREAM_IOS_FAST',
                        '-I', ROOT / 'ios/fast', '-ffp-contract=off',
                        '-frounding-math', '-fvisibility=hidden', '-fno-math-errno',
                        '-I', output / 'include', '-include', 'cstdint', *flags,
                        '-c', unit, '-o', obj], check=True)

    with ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(compile_one, units))
    (output / 'abi.txt').write_text('ios-ram-pages-guest-returns-v1\n')
    print(f'Built {len(units)} ARM64 objects in {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    compile_guest(args.source.resolve(), args.output.resolve())
