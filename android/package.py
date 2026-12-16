"""Package the locally built arm64 USA and PAL runtimes with SDL, then sign an APK."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

def run(*args):
    subprocess.run(list(map(str, args)), check=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('platform', 'tools', 'sdl-source', 'sdl-lib', 'native', 'strip', 'out'):
        parser.add_argument('--' + key, required=True, type=Path)
    parser.add_argument('--pal-native', type=Path, default=Path('build-android-pal/libmain_pal.so'))
    keys = parser.add_mutually_exclusive_group(required=True)
    keys.add_argument('--test-key', type=Path)
    keys.add_argument('--release-key', type=Path)
    parser.add_argument('--password-file', type=Path)
    args = parser.parse_args()
    if args.release_key and not (args.password_file and args.release_key.is_file() and args.password_file.is_file()):
        parser.error('Release signing requires an existing keystore and --password-file')
    checker = args.native.with_name('libdisc_check.so')
    for lib in (args.native, args.pal_native, checker):
        if not lib.is_file():
            parser.error(f'Build both Android regions first. Missing {lib}')
    here = Path(__file__).resolve().parent
    platform = args.platform.resolve() / 'android.jar'
    tools = args.tools.resolve()
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        classes, dex, assets = [tmp / name for name in ('classes', 'dex', 'assets')]
        for folder in (classes, dex, assets):
            folder.mkdir()
        java = args.sdl_source / 'android-project/app/src/main/java'
        sources = [*java.rglob('*.java'), *(here / 'java').rglob('*.java')]
        run('javac', '--release', '8', '-cp', platform, '-d', classes, *sources)
        run('jar', 'cf', tmp/'classes.jar', '-C', classes, '.')
        run(tools/'d8', '--min-api', '28', '--lib', platform, '--output', dex, tmp/'classes.jar')
        for name in ('armymensh.toml', 'hud_overrides.ini', 'armymensh_pal_probe.toml', 'hud_overrides_pal_en60.ini'):
            shutil.copyfile(here.parent/'game'/name, assets/name)
        # Include redistribution notices alongside the app's assets.
        for name in ('LICENSE', 'LICENSE-NOTICE.md', 'THIRD_PARTY_NOTICES.md'):
            shutil.copyfile(here.parent/name, assets/name)
        shutil.copyfile(args.sdl_source/'LICENSE.txt', assets/'SDL-LICENSE.txt')
        for source in ('dreamcomp/LICENSE', 'dreamcomp/engine/LICENSE', 'dreamcomp/THIRD_PARTY_NOTICES.md'):
            shutil.copyfile(here.parent/source, assets/source.replace('/', '-'))
        third_party = here.parent/'dreamcomp/engine/third_party'
        for file in third_party.rglob('*'):
            if file.is_file() and file.name.lower().startswith(('license', 'copying')):
                shutil.copyfile(file, assets/'-'.join(file.relative_to(third_party).parts))
        # Separate private prototypes from the distribution signed with the release key.
        rename = ['--rename-manifest-package', 'org.dreamcomp.armymensh.release'] if args.release_key else []
        run(tools/'aapt2', 'link', '-I', platform, '--manifest', here/'AndroidManifest.xml',
            *rename, '-A', assets, '-o', tmp/'unsigned.apk')
        with zipfile.ZipFile(tmp/'unsigned.apk', 'a', zipfile.ZIP_DEFLATED) as apk:
            apk.write(dex/'classes.dex', 'classes.dex')
            for lib in (args.native, args.pal_native, checker, args.sdl_lib):
                dest = tmp/lib.name
                shutil.copyfile(lib, dest)
                run(args.strip, '--strip-unneeded', dest)
                apk.write(dest, 'lib/arm64-v8a/' + dest.name)
        run(tools/'zipalign', '-f', '4', tmp/'unsigned.apk', tmp/'aligned.apk')
        if args.release_key:
            signing = ['--ks', args.release_key, '--ks-pass', 'file:' + str(args.password_file)]
        else:
            args.test_key.parent.mkdir(parents=True, exist_ok=True)
            if not args.test_key.exists():
                run('keytool', '-genkeypair', '-keystore', args.test_key, '-storepass', 'android',
                    '-keypass', 'android', '-alias', 'androiddebugkey', '-keyalg', 'RSA',
                    '-keysize', '2048', '-validity', '3650', '-dname', 'CN=Local Android Prototype')
            signing = ['--ks', args.test_key, '--ks-pass', 'pass:android']
        args.out.parent.mkdir(parents=True, exist_ok=True)
        run(tools/'apksigner', 'sign', *signing,
            '--out', args.out, tmp/'aligned.apk')
        run(tools/'apksigner', 'verify', '--verbose', args.out)
        run(tools/'aapt', 'dump', 'badging', args.out)

if __name__ == '__main__':
    main()
