"""Builds the on-device keyboard screens (write, writeu, write2, writee), adds them to hits.json, writes src/keys.h
and renames the home tile 'NOTE' (voice) to 'VOICE'.  Run before make_live.py, make_hits.py and make_assets.py."""
import json, os
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); SH = os.path.join(HERE, 'shots'); FD = os.path.join(HERE, 'fonts')
BG = (5, 6, 8); CARD = (17, 22, 31); EDGE = (40, 52, 74); SPEC = (28, 36, 52); WHITE = (220, 233, 255); CYAN = (72, 231, 255)
S = 4
EMO = [('😀', ':)'), ('😂', 'xD'), ('😍', '<3'), ('😎', 'B)'), ('🤔', ':?'), ('👍', '+1'), ('🙏', '(pray)'), ('🔥', '(fire)'),
       ('⚡', '(zap)'), ('🧡', '<3'), ('🚀', '(up)'), ('🎉', '(yay)'), ('🟣', '(nostr)'), ('🤙', '(hi)'), ('💜', '<3')]
ROWY = [138, 190, 242, 294]; KH = 46
# act: 0 char, 1 shift, 2 backspace, 3 symbols, 4 letters, 5 emoji, 6 space, 7 post, 8 clear
def row_keys(chars, x0, y):
    return [(x0 + 44 * i, y, 40, KH, c, 0, c) for i, c in enumerate(chars)]
def bottom(sym_label, sym_act):
    y = ROWY[3]
    return [(4, y, 56, KH, sym_label, sym_act, ''), (64, y, 56, KH, 'EMO', 5, ''), (124, y, 168, KH, '', 6, ' '), (296, y, 44, KH, '.', 0, '.'), (344, y, 100, KH, 'Post', 7, '')]
def layer(n):
    if n in (0, 1):
        up = n == 1; f = (lambda s: s.upper()) if up else (lambda s: s)
        k = row_keys(f('qwertyuiop'), 4, ROWY[0]) + row_keys(f('asdfghjkl'), 26, ROWY[1])
        k += [(4, ROWY[2], 62, KH, 'SHIFT', 1, '')] + row_keys(f('zxcvbnm'), 70, ROWY[2]) + [(382, ROWY[2], 62, KH, 'BKSP', 2, '')]
        return k + bottom('123', 3)
    if n == 2:
        k = row_keys('1234567890', 4, ROWY[0]) + row_keys('-/:;()$&@"', 4, ROWY[1])
        k += [(4, ROWY[2], 62, KH, 'Clear', 8, '')] + row_keys('.,?!\'#%', 70, ROWY[2])[:7] + [(382, ROWY[2], 62, KH, 'BKSP', 2, '')]
        return k + bottom('abc', 4)
    k = []
    for i, (e, t) in enumerate(EMO):
        k.append((4 + 88 * (i % 5), ROWY[i // 5], 84, KH, 'E' + str(i), 0, e))
    y = ROWY[3]
    k += [(4, y, 56, KH, 'abc', 4, ''), (64, y, 56, KH, 'BKSP', 2, ''), (124, y, 168, KH, '', 6, ' '), (296, y, 44, KH, 'Clr', 8, ''), (344, y, 100, KH, 'Post', 7, '')]
    return k
f_in = ImageFont.truetype(os.path.join(FD, 'inter.ttf'), 30 * S); f_in.set_variation_by_axes([560])
f_sm = ImageFont.truetype(os.path.join(FD, 'inter.ttf'), 20 * S); f_sm.set_variation_by_axes([500])
f_pst = ImageFont.truetype(os.path.join(FD, 'inter.ttf'), 22 * S); f_pst.set_variation_by_axes([700])
emf = ImageFont.truetype('/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf', 109)
def emoji_img(ch, px):
    t = Image.new('RGBA', (136, 128), (0, 0, 0, 0)); ImageDraw.Draw(t).text((0, 0), ch, font=emf, embedded_color=True)
    return t.crop(t.getbbox()).resize((px, px), Image.LANCZOS)
def draw_layer(n):
    base = Image.open(os.path.join(SH, 'nfeed.png')).convert('RGB')
    big = Image.new('RGB', (448 * S, 368 * S), BG); big.paste(base.resize((448 * S, 368 * S)), (0, 0))
    d = ImageDraw.Draw(big)
    d.rectangle((0, 44 * S, 448 * S, 368 * S), fill=BG)
    d.rectangle((16 * S, 133 * S, 432 * S, 134 * S), fill=SPEC)
    emo_paste = []
    for (x, y, w, h, lab, act, out) in layer(n):
        fill = CYAN if act == 7 else (SPEC if act in (1, 2, 3, 4, 5, 8) else CARD)
        if act == 1 and n == 1: fill = CYAN
        d.rounded_rectangle((x * S, y * S, (x + w) * S, (y + h) * S), radius=9 * S, fill=fill, outline=EDGE if act != 7 else CYAN, width=S)
        cx, cy = (x + w / 2) * S, (y + h / 2) * S
        if act == 7: d.text((cx, cy), 'Post', font=f_pst, fill=BG, anchor='mm')
        elif act == 1:
            col = BG if n == 1 else WHITE
            d.polygon([(cx, cy - 11 * S), (cx + 12 * S, cy + 1 * S), (cx + 5 * S, cy + 1 * S), (cx + 5 * S, cy + 10 * S), (cx - 5 * S, cy + 10 * S), (cx - 5 * S, cy + 1 * S), (cx - 12 * S, cy + 1 * S)], fill=col)
        elif act == 2:
            d.polygon([(cx - 14 * S, cy), (cx - 5 * S, cy - 10 * S), (cx + 14 * S, cy - 10 * S), (cx + 14 * S, cy + 10 * S), (cx - 5 * S, cy + 10 * S)], fill=None, outline=WHITE, width=2 * S)
            d.line([(cx - 2 * S, cy - 5 * S), (cx + 8 * S, cy + 5 * S)], fill=WHITE, width=2 * S); d.line([(cx + 8 * S, cy - 5 * S), (cx - 2 * S, cy + 5 * S)], fill=WHITE, width=2 * S)
        elif act == 5: emo_paste.append((emoji_img('😀', 28), int(cx / S - 14), int(cy / S - 14)))
        elif act == 6: d.rounded_rectangle((cx - 40 * S, cy - 2 * S, cx + 40 * S, cy + 2 * S), radius=2 * S, fill=EDGE)
        elif lab.startswith('E') and lab[1:].isdigit(): emo_paste.append((emoji_img(EMO[int(lab[1:])][0], 32), int(cx / S - 16), int(cy / S - 16)))
        elif act in (3, 4, 8): d.text((cx, cy), lab, font=f_sm, fill=WHITE, anchor='mm')
        else: d.text((cx, cy), lab, font=f_in, fill=WHITE, anchor='mm')
    im = big.resize((448, 368), Image.LANCZOS)
    for e, x, y in emo_paste: im.paste(e, (x, y), e)
    return im
names = ['write', 'writeu', 'write2', 'writee']
for i, nm in enumerate(names): draw_layer(i).save(os.path.join(SH, nm + '.png'))
# hits.json: header hits copied from nfeed
hj = json.load(open(os.path.join(HERE, 'hits.json')))
nf = [s for s in hj['screens'] if s['name'] == 'nfeed'][0]
hj['screens'] = [s for s in hj['screens'] if s['name'] not in names]
for nm in names:
    hj['screens'].append({'name': nm, 'id': nm, 'hits': [dict(h, id=nm + '_' + h['id']) for h in nf['hits']]})
json.dump(hj, open(os.path.join(HERE, 'hits.json'), 'w'))
# keys.h
L = ['// generated by tools/make_write_screens.py, do not edit', '#pragma once',
     'struct WKey { int16_t x, y, w, h; uint8_t act; const char *out; };']
for n in range(4):
    ks = layer(n)
    L.append('static const WKey WKEYS_%d[] = {%s};' % (n, ','.join('{%d,%d,%d,%d,%d,"%s"}' % (x, y, w, h, act, out.replace('"', '\\"')) for (x, y, w, h, lab, act, out) in ks)))
    L.append('#define NWKEYS_%d %d' % (n, len(ks)))
L.append('static const WKey* const WKEYS[4] = {WKEYS_0, WKEYS_1, WKEYS_2, WKEYS_3};')
L.append('static const int NWKEYS[4] = {NWKEYS_0, NWKEYS_1, NWKEYS_2, NWKEYS_3};')
L.append('struct WEmo { const char *u; const char *tag; };')
L.append('static const WEmo WEMO[%d] = {%s};' % (len(EMO), ','.join('{"%s","%s"}' % (e, t) for e, t in EMO)))
open(os.path.join(HERE, '..', 'src', 'keys.h'), 'w').write('\n'.join(L) + '\n')
# home tile: NOTE (voice) -> VOICE
im = Image.open(os.path.join(SH, 'home.png')).convert('RGB'); a = im.load()
reg = (231, 162, 297, 182)
mx = max(((a[x, y][0] + a[x, y][1] + a[x, y][2]) // 3, a[x, y]) for x in range(reg[0], reg[2]) for y in range(reg[1], reg[3]))[1]
big = Image.new('RGB', (66 * S, 20 * S), BG); bd = ImageDraw.Draw(big)
fl = ImageFont.truetype(os.path.join(FD, 'inter.ttf'), 13 * S); fl.set_variation_by_axes([500])
bd.text((33 * S, 10 * S), 'VOICE', font=fl, fill=mx, anchor='mm')
im.paste(big.resize((66, 20), Image.LANCZOS), (reg[0], reg[1])); im.save(os.path.join(SH, 'home.png'))
print('ok', mx)
