#!/usr/bin/env python3
"""Gets everything the build needs that this repository does not contain.

    ./setup.py --gamecube GAME --ps2 GAME

GAME is your own copy of the USA disc: a disc image (.iso, .gcm, .ciso, .rvz for the GameCube, .iso for the PS2) or an
archive (.7z, .zip) with one inside. Nothing is changed in either file.

It fetches the decompiled source at fixed versions, applies patches/, and reads the rest from your discs into
game/, geninclude/ and data/. Git ignores those three folders: they hold parts of the game and must not be published."""
import argparse, hashlib, os, re, shutil, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
SOURCES = [   # folder, address, version
    ('game', 'https://github.com/ShulkMaster/mk-deception.git', 'c35b04f'),
    ('game/extern/gameware', 'https://github.com/ShulkMaster/gameware.git', '3bf7a4b82719b139d93ee88b69859c6a95ac2f2b'),
    ('game/extern/sdk', 'https://github.com/PrimeDecomp/sdk.git', '47b4f664402c8fce520bacbc60d49ce682317307')]
GC_DOL = 'ef001212c6cd4da3194c041d24956a61bc5e9fcd'
PS2_ELF = '7657eff03bbfd816c541693812ab6bea076f0cf9'
PS2_FILES = '''beetlelair fallingcliff scorpion scorpion_alt subzero subzero_alt
    gameart fatalityanims misc_anims_list permanent_strings pselect screen_engine'''.split()
PS2_SOUNDS = '''permanent fightfx1 announcr announcr_names bg_beetle_lair bg_kollapsing_kliffs c_scorpion c_subzero
    fighter_scorp fighter_sz fs_concrete fs_dirt fs_marble fs_wood shell music_fatality music_tune_3 music_tune_7'''.split()

def say(text): print('==', text, flush=True)
def stop(text): sys.exit('setup: ' + text)
def run(*command, cwd=ROOT, **more): return subprocess.run([str(c) for c in command], cwd=cwd, check=True, **more)
def path(*parts): return os.path.join(ROOT, *parts)
def sha1(data): return hashlib.sha1(data).hexdigest()

def check_tools():
    missing = [t for t in ('git', 'clang', 'pkg-config', 'bsdtar') if not shutil.which(t)]
    if sys.platform != 'darwin' or os.uname().machine != 'arm64': stop('only Macs with Apple silicon work so far (see docs/DECISIONS.md)')
    if missing: stop('missing: ' + ', '.join(missing))
    if subprocess.run(['pkg-config', '--exists', 'sdl3']).returncode: stop('SDL 3 is missing: brew install sdl3')

def disc_image(file, endings, folder):
    """The disc image itself, taken out of an archive first when there is one."""
    file = os.path.abspath(os.path.expanduser(file))
    if not os.path.isfile(file): stop('no such file: ' + file)
    if file.lower().endswith(endings): return file
    listed = subprocess.run(['bsdtar', '-tf', file], capture_output=True, text=True)
    inside = [n for n in listed.stdout.splitlines() if n.lower().endswith(endings)]
    if listed.returncode or len(inside) != 1: stop(f'expected one disc image ({", ".join(endings)}) in {file}')
    say('unpacking ' + os.path.basename(file))
    image = os.path.join(folder, 'disc' + os.path.splitext(inside[0])[1].lower())
    with open(image, 'wb') as out: run('bsdtar', '-xOf', file, inside[0], stdout=out)
    return image

def fetch():
    for folder, address, version in SOURCES:
        here = path(folder)
        if not os.path.isdir(os.path.join(here, '.git')):
            say('fetching ' + address)
            run('git', 'clone', '-q', '-c', 'core.autocrlf=false', address, here)
            run('git', 'checkout', '-q', '--detach', version, cwd=here)
        elif subprocess.run(['git', 'merge-base', '--is-ancestor', version, 'HEAD'], cwd=here).returncode:
            stop(f'{folder} is not at version {version[:7]}; move it away and run setup again')
    for folder, patch in (('game', 'mk-deception'), ('game/extern/gameware', 'gameware')):
        patch = path('patches', patch + '.patch'); apply = ['git', 'apply', '--unidiff-zero']
        used = os.path.join(path(folder), '.git', 'applied.patch')      # what an earlier setup put in, to take out again after an update
        if subprocess.run([*apply, '--check', '-R', patch], cwd=path(folder), capture_output=True).returncode:
            if os.path.exists(used): run(*apply, '-R', used, cwd=path(folder))
            run(*apply, patch, cwd=path(folder))
        shutil.copy(patch, used)

def from_gamecube(image):
    """Tables that the decompiled source leaves out, from the program on the disc, by the decompilation's own tools."""
    game = path('game'); dtk = path('game/build/tools/dtk')
    if not os.path.exists(dtk):
        say('fetching decomp-toolkit')
        run(sys.executable, 'tools/download_tool.py', 'dtk', 'build/tools/dtk', '--tag', 'v1.8.3', cwd=game)
    dol = path('game/orig/GQNE5D/sys/main.dol'); os.makedirs(os.path.dirname(dol), exist_ok=True)
    run(dtk, 'vfs', 'cp', image + ':sys/main.dol', dol, cwd=game, stdout=subprocess.DEVNULL)
    if sha1(open(dol, 'rb').read()) != GC_DOL: stop('that is not the USA GameCube disc (GQNE5D)')
    say('reading the GameCube program')
    build = path('game/build/GQNE5D'); out = path('geninclude')
    run(dtk, '--log-level', 'warn', 'dol', 'split', 'config/GQNE5D/config.yml', 'build/GQNE5D', cwd=game)
    run(sys.executable, 'tools/generate_gcdisplay_assets.py', build + '/obj/gcdisplay.o', out + '/platform', cwd=game)
    run(sys.executable, 'tools/generate_retail_includes.py', '--object-root', build + '/obj', '--output-root', out, cwd=game)
    run(sys.executable, 'tools/generate_asm_sequences.py', '--manifest', 'config/GQNE5D/asm_sequences.json',
        '--version', 'GQNE5D', '--build-root', 'build', cwd=game)
    os.makedirs(out + '/runtime', exist_ok=True)
    shutil.copy(build + '/include/runtime/asm_sequences.inc', out + '/runtime')
    run(sys.executable, 'tools/move_tables.py', out + '/src/game/moves_scan_tables.inc')

def host_imports():
    """RenderWare's list of outside functions, with this machine's own headers for the C library part."""
    s = open(path('game/extern/gameware/include/gameware/imports.h')).read()
    a, b = s.index('void *memset('), s.index('void *__va_arg(')
    s = s[:a] + ''.join(f'#include <{h}.h>\n' for h in ('stdarg', 'stdlib', 'string', 'stdio', 'math')) + s[b:]
    s = s.replace('GAMEWARE_IMPORTS_H', 'MKD_HOST_IMPORTS_H')
    s = s.replace('#ifdef GW_IMPORTS_HEADER\n#include GW_IMPORTS_HEADER\n#endif\n\n#ifndef GW_IMPORTS_HEADER\n', '')
    s = s.replace('#include "gameware/imports_gxvert.h"\n#endif', '')
    os.makedirs(path('geninclude/host/gameware'), exist_ok=True); open(path('geninclude/host/gameware/imports.h'), 'w').write(s)

class Iso:
    """Just enough of ISO 9660 to find a file by its path."""
    def __init__(self, file):
        self.f = open(file, 'rb'); self.f.seek(16 * 2048); d = self.f.read(2048)
        if d[1:6] != b'CD001': stop('the PS2 image is not a plain .iso')
        self.root = struct.unpack_from('<I4xI', d, 156 + 2)
    def find(self, name):
        at = self.root
        for part in name.split('/'):
            self.f.seek(at[0] * 2048); d = self.f.read(at[1]); i = 0; at = None
            while i < len(d):
                if d[i] == 0: i = (i // 2048 + 1) * 2048; continue
                if d[i + 33:i + 33 + d[i + 32]].split(b';')[0].decode('latin1') == part: at = struct.unpack_from('<I4xI', d, i + 2); break
                i += d[i]
            if at is None: stop(f'{name} is not on the PS2 disc')
        return at[0] * 2048, at[1]
    def read(self, start, size): self.f.seek(start); return self.f.read(size)

def from_ps2(image, folder):
    iso = Iso(image); elf = iso.read(*iso.find('SLUS_208.81'))
    if sha1(elf) != PS2_ELF: stop('that is not the USA PS2 disc (SLUS-20881)')
    say('reading models, textures and scripts from the PS2 disc')
    pak, _ = iso.find('MKDA.PAK'); names = {}
    count, at, text = struct.unpack_from('<3I', iso.read(pak, 20), 8)
    index = iso.read(pak + at, 12 * count + text)
    for i in range(count):
        n, start, size = struct.unpack_from('<3I', index, 12 * i); n += 12 * count
        names[index[n:index.index(b'\0', n)].decode().split('\\')[-1].lower()] = pak + start, size
    os.makedirs(path('data'), exist_ok=True)
    for name in PS2_FILES: open(path('data', name + '.ssf'), 'wb').write(iso.read(*names[name + '.ssf']))
    say('reading sounds and music from the PS2 disc')
    parts = []
    for name in ('SLUS_208.81', 'SNDSPS2/MSLASSET.MS2', 'SNDSPS2/MSLASSET.MS4'):
        start, left = iso.find(name); parts.append(os.path.join(folder, os.path.basename(name))); iso.f.seek(start)
        with open(parts[-1], 'wb') as out:
            while left: block = iso.f.read(min(left, 1 << 24)); out.write(block); left -= len(block)
    os.makedirs(path('geninclude/src/runtime'), exist_ok=True)
    run(sys.executable, 'tools/file_tables.py', parts[0], 'game/include/runtime/mk_fileinfo.h',
        'geninclude/src/runtime/mk_fileinfo_data.inc', stdout=subprocess.DEVNULL)
    run(sys.executable, 'tools/sounds.py', *parts, *PS2_SOUNDS, stdout=subprocess.DEVNULL)

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--gamecube', required=True, metavar='GAME'); p.add_argument('--ps2', required=True, metavar='GAME')
    a = p.parse_args(); check_tools()
    with tempfile.TemporaryDirectory(prefix='.setup-', dir=ROOT) as folder:
        fetch()
        from_gamecube(disc_image(a.gamecube, ('.iso', '.gcm', '.ciso', '.rvz'), folder))
        host_imports()
        for f in os.listdir(folder): os.remove(os.path.join(folder, f))     # a disc image is large; keep one at a time
        from_ps2(disc_image(a.ps2, ('.iso',), folder), folder)
    say('ready: now run ./build.sh')

if __name__ == '__main__': main()
