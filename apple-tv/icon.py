"""Draws the app's icon: our own lettering, nothing from the game. Needs Pillow; only for those who change the icon."""
import json, os
from PIL import Image, ImageDraw, ImageFont
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'Assets.xcassets')
INFO = {'info': {'author': 'xcode', 'version': 1}}
def font(size): return ImageFont.truetype('/System/Library/Fonts/Supplemental/Copperplate.ttc', size, index=1)
def back(w, h):
    im = Image.new('RGB', (w, h)); d = ImageDraw.Draw(im)
    for y in range(h): k = 1 - abs(y / h - 0.45) * 1.5; d.line((0, y, w, y), fill=(int(18 + 92 * k), int(6 + 8 * k), int(8 + 6 * k)))
    return im
def front(w, h):
    im = Image.new('RGBA', (w, h)); d = ImageDraw.Draw(im); u = min(h, w * 0.6)
    for text, size, y, color in (('MK', 0.42, 0.36, (236, 190, 92, 255)), ('DECEPTION', 0.135, 0.66, (240, 226, 200, 255)), ('DEFINITIVE EDITION', 0.062, 0.79, (214, 160, 80, 255))):
        d.text((w / 2, h * 0.5 + (y - 0.5) * u), text, font=font(int(size * u)), fill=color, anchor='mm')
    return im
def write(folder, contents):
    os.makedirs(os.path.join(here, folder), exist_ok=True); json.dump(contents, open(os.path.join(here, folder, 'Contents.json'), 'w'), indent=1)
def images(folder, make, w, h, scales):
    write(folder, dict(INFO, images=[{'idiom': 'tv', 'scale': f'{s}x', 'filename': f'{s}x.png'} for s in scales]))
    for s in scales: make(w * s, h * s).save(os.path.join(here, folder, f'{s}x.png'), optimize=True)
def flat(w, h): im = back(w, h); f = front(w, h); im.paste(f, (0, 0), f); return im
write('', INFO); B = 'Icon.brandassets'; assets = []
for name, w, h, scales in (('Small', 400, 240, (1, 2)), ('Large', 1280, 768, (1,))):
    write(f'{B}/{name}.imagestack', dict(INFO, layers=[{'filename': 'Front.imagestacklayer'}, {'filename': 'Back.imagestacklayer'}]))
    for layer, make in (('Front', front), ('Back', back)):
        write(f'{B}/{name}.imagestack/{layer}.imagestacklayer', INFO); images(f'{B}/{name}.imagestack/{layer}.imagestacklayer/Content.imageset', make, w, h, scales)
    assets.append({'filename': f'{name}.imagestack', 'idiom': 'tv', 'role': 'primary-app-icon', 'size': f'{w}x{h}'})
for name, w, role in (('Shelf', 1920, 'top-shelf-image'), ('Wide', 2320, 'top-shelf-image-wide')):
    images(f'{B}/{name}.imageset', flat, w, 720, (1, 2)); assets.append({'filename': f'{name}.imageset', 'idiom': 'tv', 'role': role, 'size': f'{w}x720'})
write(B, dict(INFO, assets=assets))
