"""Link the user's translated ARM64 objects against the iOS runtime on Linux."""
from pathlib import Path
import argparse
import hashlib
import plistlib
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
IDENTIFIER = "org.dreamcomp.armymensh"
VERSION = "0.1.0"


def plist(folder, name, framework=False):
    fields = dict(CFBundleDevelopmentRegion="en", CFBundleExecutable=name,
                  CFBundleIdentifier=IDENTIFIER + (".engine" if framework else ""),
                  CFBundleName=name, CFBundleInfoDictionaryVersion="6.0",
                  CFBundlePackageType="FMWK" if framework else "APPL",
                  CFBundleShortVersionString=VERSION, CFBundleVersion="10",
                  CFBundleSupportedPlatforms=["iPhoneOS"], MinimumOSVersion="16.0",
                  UIDeviceFamily=[1, 2], DTPlatformName="iphoneos")
    if not framework:
        fields.update(CFBundleDisplayName="Sarge’s Heroes", LSRequiresIPhoneOS=True,
                      UIRequiresFullScreen=True, UIStatusBarHidden=True,
                      UIFileSharingEnabled=True, LSSupportsOpeningDocumentsInPlace=True,
                      UILaunchScreen={}, UIRequiredDeviceCapabilities=["arm64", "metal"],
                      UISupportedInterfaceOrientations=["UIInterfaceOrientationLandscapeLeft",
                                                        "UIInterfaceOrientationLandscapeRight"])
    (folder / "Info.plist").write_bytes(plistlib.dumps(fields, fmt=plistlib.FMT_BINARY))


def package(runtime, guest, output):
    if (guest / 'abi.txt').read_text().strip() != 'ios-ram-pages-free-movement-v2':
        raise ValueError('Recompile both regions with the current runtime memory layout')
    revision = (runtime / 'revision.txt').read_text().strip()
    current = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    if current != revision and (len(revision) != 40 or
            any(c not in "0123456789abcdef" for c in revision) or
            subprocess.call(["git", "diff", "--quiet", revision, current, "--",
                             "dreamcomp", "game", "src", "ios/app", "ios/CMakeLists.txt",
                             "ios/check.sh", "ios/fast", "ios/guest.py"], cwd=ROOT)):
        raise ValueError("Use the iOS runtime from the same Git revision")
    objs = []
    for name, count in [('armymensh', 7), ('armymensh_pal_probe', 4), ('armymensh_pal_en60', 2)]:
        folder = guest / 'objects' / name
        parts = sorted(folder.glob('part_*.o'))
        reloc = sorted(folder.glob(name + '_reloc_*.o'))
        if not parts or len(reloc) != count or not (folder / 'registry.o').is_file():
            raise ValueError("Incomplete translation for " + name)
        objs.extend([*parts, folder / 'registry.o', *reloc])
    objs.append(guest / 'objects' / 'armymensh_pal_xfer' / 'armymensh_pal_xfer.o')
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        stage = Path(temp)
        app = stage / 'Payload' / 'ArmyMen.app'
        framework = app / 'Frameworks' / 'ArmyEngine.framework'
        framework.mkdir(parents=True)
        engine = framework / 'ArmyEngine'
        shutil.copyfile(runtime / 'ArmyEngine', engine)
        engine.chmod(0o755)
        plist(framework, 'ArmyEngine', True)
        plist(app, 'ArmyMen')
        # No Apple SDK is copied. Clang emits these memory and stack guard imports
        # in the freestanding translation. Additional dependencies fail to link.
        system = stage / 'libSystem.tbd'
        system.write_text("""--- !tapi-tbd-v3
archs: [ arm64 ]
platform: ios
install-name: '/usr/lib/libSystem.B.dylib'
exports:
  - archs: [ arm64 ]
    symbols: [ _memset, _memcpy, ___stack_chk_guard, ___stack_chk_fail, dyld_stub_binder ]
...
""")
        launcher = stage / "main.o"
        subprocess.run(['clang', '-target', 'arm64-apple-ios16.0', '-x', 'c', '-O2', '-c',
                        '-o', launcher, '-'], check=True, text=True, input="""
extern int army_ios_run(int, char **);
int main(int argc, char **argv) { return army_ios_run(argc, argv); }
""")
        binary = app / 'ArmyMen'
        subprocess.run(['ld64.lld', '-arch', 'arm64', '-platform_version', 'ios', '16.0', '18.5',
                        '-pie', '-fixup_chains', '-rpath', '@executable_path/Frameworks',
                        '-no_adhoc_codesign', '-o', binary, launcher, *objs, engine, system], check=True)
        binary.chmod(0o755)
        for f in ['armymensh.toml', 'hud_overrides.ini', 'armymensh_pal_probe.toml', 'hud_overrides_pal_en60.ini']:
            shutil.copyfile(ROOT / 'game' / f, app / f)
        notices = app / "Notices"
        notices.mkdir()
        for f in ['LICENSE', 'LICENSE-NOTICE.md', 'THIRD_PARTY_NOTICES.md']:
            shutil.copyfile(ROOT / f, notices / f)
        for f in ['SDL.txt', 'MoltenVK.txt', 'revision.txt']:
            shutil.copyfile(runtime / f, notices / f)
        for f in ['LICENSE', 'THIRD_PARTY_NOTICES.md']:
            shutil.copyfile(ROOT / 'dreamcomp' / f, notices / ('Dreamcomp-' + f))
        for f in (ROOT / 'dreamcomp/engine/third_party').rglob('*'):
            if f.is_file() and f.name.lower().startswith(('copying', 'license')):
                rel = f.relative_to(ROOT / 'dreamcomp/engine/third_party')
                shutil.copyfile(f, notices / '-'.join(rel.parts))
        for file in (binary, engine):
            headers = subprocess.check_output(['llvm-objdump', '--macho', '--private-headers', file], text=True)
            if 'platform ios' not in headers or 'minos 16.0' not in headers:
                raise ValueError(f'Expected iOS 16 device binary at {file.name}')
            subprocess.run(['llvm-lipo', file, '-verify_arch', 'arm64'], check=True)
            subprocess.run(['llvm-objdump', '--macho', '--dylibs-used', file], check=True)
        archive = stage / 'prototype.ipa'
        with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for f in sorted(app.rglob('*')):
                if f.is_file():
                    z.write(f, f.relative_to(stage))
        with zipfile.ZipFile(archive) as z:
            if z.testzip() or any(n.lower().endswith(('.chd', '.bin', '.gdi', '.cdi', '.cue')) for n in z.namelist()):
                raise ValueError("IPA integrity or file check failed")
        archive.replace(output)
        print(output, hashlib.sha256(output.read_bytes()).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runtime', type=Path)
    parser.add_argument('guest', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    package(args.runtime.resolve(), args.guest.resolve(), args.output.resolve())
