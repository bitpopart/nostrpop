"""Rebuilds shots/moods.png (9 moods, 5 columns) and shots/boot.png (blank where the nostrich face is drawn live), and rewrites the moods hits in hits.json.
Reads the original screens from tools/src (moods_8.png, boot_orig.png) so it can be run again."""
import json, os
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(HERE, 'src'); SH = os.path.join(HERE, 'shots')
old = Image.open(os.path.join(SRC, 'moods_8.png')).convert('RGB'); BG = old.getpixel((4, 330))
TILE = (98, 118)
def otile(i): x = 16 + 108 * (i % 4); y = 48 + 130 * (i // 4); return old.crop((x, y, x + TILE[0], y + TILE[1]))
tiles = [otile(i) for i in range(8)]
# the first tile was drawn highlighted: borrow the frame of the second tile and keep only the content of the first
frame = tiles[1].copy(); frame.paste(tiles[0].crop((8, 8, TILE[0] - 8, 94)), (8, 8)); ImageDraw.Draw(frame).rectangle((8, 95, TILE[0] - 9, TILE[1] - 9), fill=tiles[1].getpixel((8, 8))); tiles[0] = frame
# label colour and font
lab = max((tiles[1].getpixel((x, y)) for x in range(20, 80) for y in range(94, 112)), key=lambda c: sum(c))
JBM = ImageFont.truetype(os.path.join(HERE, 'fonts', 'jbm-500.ttf'), 13)
# nostrich tile
S4 = 4; fill = tiles[1].getpixel((8, 8)); pg = BG
nt = tiles[1].copy(); d = ImageDraw.Draw(nt)
d.rectangle((5, 5, TILE[0] - 6, TILE[1] - 6), fill=fill)          # clear the content
big = Image.new('RGB', (TILE[0] * S4, 80 * S4), fill); bd = ImageDraw.Draw(big)
PUR = (176, 112, 255); sc = 1.5 * S4                                # svg units -> big pixels
cx, cy = TILE[0] * S4 / 2, 40 * S4
def P(x, y): return ((x - 420.5) * sc + cx, (y - 314.3) * sc + cy)
for ex in (410.69, 430.62):
    a = P(ex - 2.53, 298.01 - 5.91); b = P(ex + 2.53, 298.01 + 5.91); bd.ellipse((a[0], a[1], b[0], b[1]), fill=PUR)
m = Image.open('/tmp/nos_mask.png').convert('L'); x0, y0 = P(402.63, 306.69); x1, y1 = P(438.36, 336.57)
m = m.resize((int(x1 - x0), int(y1 - y0)), Image.LANCZOS); big.paste(Image.new('RGB', m.size, PUR), (int(x0), int(y0)), m)
nt.paste(big.resize((TILE[0], 80), Image.LANCZOS).crop((4, 0, TILE[0] - 4, 80)), (4, 16))
d = ImageDraw.Draw(nt); d.rectangle((5, 96, TILE[0] - 6, TILE[1] - 6), fill=fill); d.text((TILE[0] // 2, 105), 'nostrich', font=JBM, fill=lab, anchor='mm')
ImageDraw.Draw(tiles[0]).text((TILE[0] // 2, 105), 'happy', font=JBM, fill=lab, anchor='mm')
tiles.append(nt)
# new moods screen: 5 columns x 2 rows of 82x98 tiles
im = Image.new('RGB', (448, 368), BG); im.paste(old.crop((0, 0, 448, 44)), (0, 0))
TW, TH, PX, PY, GX, GY = 82, 98, 8, 52, 88, 110
hits_new = []
for i, t in enumerate(tiles):
    x = PX + GX * (i % 5); y = PY + GY * (i // 5)
    im.paste(t.resize((TW, TH), Image.LANCZOS), (x, y))
    hits_new += [{'id': 'mdc%d' % i, 'x': x, 'y': y, 'w': TW, 'h': TH, 't': 'mood:%d' % i, 'a': ''}]
dd = ImageDraw.Draw(im); f2 = ImageFont.truetype(os.path.join(HERE, 'fonts', 'inter.ttf'), 14)
dd.text((224, 300), 'tap a face', font=f2, fill=(110, 122, 145), anchor='mm')
im.save(os.path.join(SH, 'moods.png'))
hj = json.load(open(os.path.join(HERE, 'hits.json')))
for sc_ in hj['screens']:
    if sc_['name'] == 'moods': sc_['hits'] = hits_new + [e for e in sc_['hits'] if not e['t'].startswith('mood:')]
json.dump(hj, open(os.path.join(HERE, 'hits.json'), 'w'))
# boot screen: blank where the face is drawn live
b = Image.open(os.path.join(SRC, 'boot_orig.png')).convert('RGB'); ImageDraw.Draw(b).rectangle((100, 46, 348, 232), fill=b.getpixel((4, 4))); b.save(os.path.join(SH, 'boot.png'))
c = Image.new('RGB', (900, 370)); c.paste(im, (0, 0)); c.paste(b, (452, 0)); c.save('/tmp/nos_screens.png')
