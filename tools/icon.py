"""Makes the app's icons from the title screen's video on your disc: icons/mkd.ico for Windows, icons/mkd.icns for a Mac and
apple-tv/Assets.xcassets for an Apple TV, and ios/Assets.xcassets for an iPhone or iPad. setup.py runs this. The pictures are parts of the game: never commit them."""
import json, os, shutil, struct, subprocess, sys, tempfile, zlib
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INFO = {'info': {'author': 'xcode', 'version': 1}}

def draw(video, wanted):
    """The pictures of tools/icon.c as PNG files, by kind and size."""
    with tempfile.TemporaryDirectory(prefix='.setup-', dir=ROOT) as folder:
        tool, raw = os.path.join(folder, 'icon.exe'), os.path.join(folder, 'pictures')
        subprocess.run(['clang', '-O2', '-D_USE_MATH_DEFINES', 'tools/icon.c', 'src/movie_file.c', '-o', tool, *([] if os.name == 'nt' else ['-lm'])], cwd=ROOT, check=True)
        subprocess.run([tool, video, raw, *(str(x) for k in wanted for x in k)], check=True)
        made = {}
        with open(raw, 'rb') as f:
            for kind, w, h in wanted: made[kind, w, h] = png(f.read(w * h * 4), w, h, kind in ('middle', 'front', 'mac', 'mac-emblem'))
    return made

def less(a, b):
    """Each byte of a minus that of b, with whole numbers as long as the line: a loop over the bytes is slow."""
    n = len(a); low, top = int.from_bytes(b'\x7f' * n, 'little'), int.from_bytes(b'\x80' * n, 'little'); a, b = int.from_bytes(a, 'little'), int.from_bytes(b, 'little')
    return (((a | top) - (b & low)) ^ ((a ^ b ^ top) & top)).to_bytes(n, 'little')

def png(pixels, w, h, clear):
    if not clear:
        rgb = bytearray(w * h * 3)
        for c in range(3): rgb[c::3] = pixels[c::4]
        pixels = bytes(rgb)       # an Apple TV's lowest layer may not have see-through parts
    n = 4 if clear else 3; row = w * n; lines = []; above = bytes(row)
    for y in range(h):       # each line as its difference from the one above
        line = pixels[y * row:(y + 1) * row]; lines.append(b'\2' + less(line, above)); above = line
    part = lambda name, data: struct.pack('>I', len(data)) + name + data + struct.pack('>I', zlib.crc32(name + data))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>2I5B', w, h, 8, 6 if clear else 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(b''.join(lines), 6)) + part(b'IEND', b'')

WINDOWS = [('title' if n > 64 else 'emblem', n, n) for n in (256, 128, 64, 48, 40, 32, 24, 20, 16)]       # the lettering cannot be read in the small ones
MAC = [('mac' if n > 64 else 'mac-emblem', n, n) for n in (1024, 512, 256, 128, 64, 32, 16)]
MAC_NAMES = ((b'icp4', 16), (b'icp5', 32), (b'ic07', 128), (b'ic08', 256), (b'ic09', 512), (b'ic10', 1024), (b'ic11', 32), (b'ic12', 64), (b'ic13', 256), (b'ic14', 512))
LAYERS = 'front', 'middle', 'back'
TV_ICONS = ('Small', 400, 240, (1, 2)), ('Large', 1280, 768, (1,))
TV_SHELVES = ('Shelf', 1920, 'top-shelf-image'), ('Wide', 2320, 'top-shelf-image-wide')

def for_windows(made, file):
    at = 6 + 16 * len(WINDOWS); head = struct.pack('<3H', 0, 1, len(WINDOWS)); body = b''
    for k in WINDOWS: head += struct.pack('<4B2H2I', k[1] & 255, k[2] & 255, 0, 0, 1, 32, len(made[k]), at + len(body)); body += made[k]
    open(file, 'wb').write(head + body)

def for_mac(made, file):
    made = {k[1]: made[k] for k in MAC}; body = b''.join(name + struct.pack('>I', len(made[n]) + 8) + made[n] for name, n in MAC_NAMES)
    open(file, 'wb').write(b'icns' + struct.pack('>I', len(body) + 8) + body)

def for_apple_tv(made, here):
    shutil.rmtree(here, ignore_errors=True)
    def write(folder, contents): os.makedirs(os.path.join(here, folder), exist_ok=True); json.dump(contents, open(os.path.join(here, folder, 'Contents.json'), 'w'), indent=1)
    def images(folder, kind, w, h, scales):
        write(folder, dict(INFO, images=[{'idiom': 'tv', 'scale': f'{s}x', 'filename': f'{s}x.png'} for s in scales]))
        for s in scales: open(os.path.join(here, folder, f'{s}x.png'), 'wb').write(made[kind, w * s, h * s])
    write('', INFO); brand = 'Icon.brandassets'; assets = []
    for name, w, h, scales in TV_ICONS:
        write(f'{brand}/{name}.imagestack', dict(INFO, layers=[{'filename': f'{k.title()}.imagestacklayer'} for k in LAYERS]))
        for k in LAYERS:
            write(f'{brand}/{name}.imagestack/{k.title()}.imagestacklayer', INFO)
            images(f'{brand}/{name}.imagestack/{k.title()}.imagestacklayer/Content.imageset', k, w, h, scales)
        assets.append({'filename': f'{name}.imagestack', 'idiom': 'tv', 'role': 'primary-app-icon', 'size': f'{w}x{h}'})
    for name, w, role in TV_SHELVES:
        images(f'{brand}/{name}.imageset', 'title', w, 720, (1, 2)); assets.append({'filename': f'{name}.imageset', 'idiom': 'tv', 'role': role, 'size': f'{w}x720'})
    write(brand, dict(INFO, assets=assets))

PHONE = ('title', 1024, 1024)       # the system makes the smaller ones
def for_phone(made, here):
    shutil.rmtree(here, ignore_errors=True); folder = os.path.join(here, 'Icon.appiconset'); os.makedirs(folder)
    json.dump(INFO, open(os.path.join(here, 'Contents.json'), 'w'), indent=1)
    json.dump(dict(INFO, images=[{'idiom': 'universal', 'platform': 'ios', 'size': '1024x1024', 'filename': 'icon.png'}]), open(os.path.join(folder, 'Contents.json'), 'w'), indent=1)
    open(os.path.join(folder, 'icon.png'), 'wb').write(made[PHONE])

def main():
    data = os.path.join(ROOT, sys.argv[1] if len(sys.argv) > 1 else 'data')
    video = next(f for f in (os.path.join(data, 'movies', n + '.SFD') for n in ('TITLEW', 'TITLEN')) if os.path.exists(f))
    tv = sys.platform == 'darwin'       # only a Mac can build the Apple TV and iPhone apps
    wanted = WINDOWS + MAC
    if tv: wanted += [(k, w * s, h * s) for _, w, h, scales in TV_ICONS for s in scales for k in LAYERS] + [('title', w * s, 720 * s) for _, w, _ in TV_SHELVES for s in (1, 2)] + [PHONE]
    made = draw(video, wanted); os.makedirs(os.path.join(ROOT, 'icons'), exist_ok=True)
    for_windows(made, os.path.join(ROOT, 'icons', 'mkd.ico')); for_mac(made, os.path.join(ROOT, 'icons', 'mkd.icns'))
    if tv: for_apple_tv(made, os.path.join(ROOT, 'apple-tv', 'Assets.xcassets')); for_phone(made, os.path.join(ROOT, 'ios', 'Assets.xcassets'))
if __name__ == '__main__': main()
