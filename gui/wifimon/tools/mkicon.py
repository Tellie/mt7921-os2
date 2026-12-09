# makes wifimon.ico (OS/2 1.x colour icon array: 16,20,32,40,48) + wifimon.png preview
import struct
from PIL import Image, ImageDraw, ImageFilter

def art(S):
    s = S/256.0
    im = Image.new('RGBA', (256, 256), (0,0,0,0))
    # tile with vertical gradient
    grad = Image.new('RGBA', (256, 256))
    gd = ImageDraw.Draw(grad)
    for y in range(256):
        t = y/255
        c = (int(0x2b+(0x10-0x2b)*t), int(0x8c+(0x4a-0x8c)*t), int(0xe6+(0x9a-0xe6)*t), 255)
        gd.line([(0,y),(255,y)], fill=c)
    mask = Image.new('L', (256,256), 0)
    ImageDraw.Draw(mask).rounded_rectangle([8,8,247,247], radius=52, fill=255)
    im.paste(grad, (0,0), mask)
    d = ImageDraw.Draw(im)
    # highlight
    hl = Image.new('L', (256,256), 0)
    ImageDraw.Draw(hl).ellipse([-60,-170,316,110], fill=60)
    hl = Image.composite(hl, Image.new('L',(256,256),0), mask)
    im = Image.composite(Image.new('RGBA',(256,256),(255,255,255,255)), im, hl.point(lambda v: v)) if False else im
    white = Image.new('RGBA', (256,256), (255,255,255,255))
    im.paste(white, (0,0), hl)
    d = ImageDraw.Draw(im)
    # wifi arcs
    cx, cy = 128, 150
    w = 22 if S >= 32 else 28
    for r in (118, 82, 46):
        d.arc([cx-r, cy-r, cx+r, cy+r], 225, 315, fill=(255,255,255,255), width=w)
    d.ellipse([cx-17, cy-17, cx+17, cy+17], fill=(255,255,255,255))
    # green activity line along the bottom
    if S >= 32:
        pts = [(40,222),(78,208),(108,216),(146,196),(180,204),(216,186)]
        d.line(pts, fill=(0x6c,0xe0,0x4a,255), width=14, joint='curve')
    im = Image.composite(im, Image.new('RGBA',(256,256),(0,0,0,0)), mask)
    return im.resize((S, S), Image.LANCZOS)

def os2_ico(sizes, fn):
    entries = []
    for S in sizes:
        im = art(S)
        alpha = im.split()[3]
        # flatten semi-transparent edges onto a neutral grey so they look fine on any desktop
        bg = Image.new('RGBA', im.size, (0xc0,0xc0,0xc0,255))
        flat = Image.alpha_composite(bg, im).convert('RGB')
        q = flat.quantize(colors=256, method=Image.MEDIANCUT)
        pal = q.getpalette()[:768]
        pal += [0]*(768-len(pal))
        entries.append((S, q, pal, alpha))
    BA, BFH = 40, 26
    hdr_each = BA + 6 + BFH + 768
    off = hdr_each * len(entries)
    headers, bits = b'', b''
    for i, (S, q, pal, alpha) in enumerate(entries):
        mrow = ((S + 31)//32)*4
        crow = ((S*8 + 31)//32)*4
        # mask: XOR rows then AND rows (bottom-up)
        xor = b'\0'*mrow*S
        andm = b''
        for y in range(S-1, -1, -1):
            row = bytearray(mrow)
            for x in range(S):
                if alpha.getpixel((x, y)) < 110:
                    row[x//8] |= 0x80 >> (x % 8)
            andm += bytes(row)
        maskbits = xor + andm
        col = b''
        for y in range(S-1, -1, -1):
            row = bytearray(crow)
            for x in range(S):
                row[x] = 0 if alpha.getpixel((x, y)) < 110 else q.getpixel((x, y))
            col += bytes(row)
        moff = off + len(bits); bits += maskbits
        coff = off + len(bits); bits += col
        nxt = 0 if i == len(entries)-1 else hdr_each*(i+1)
        h = struct.pack('<2sIIHH', b'BA', BA, nxt, 0, 0)
        h += struct.pack('<2sIhhI', b'CI', BFH, S//2, S//2, moff) + struct.pack('<IHHHH', 12, S, S*2, 1, 1)
        h += bytes([0,0,0, 255,255,255])
        h += struct.pack('<2sIhhI', b'CI', BFH, S//2, S//2, coff) + struct.pack('<IHHHH', 12, S, S, 1, 8)
        h += bytes(sum(([pal[j*3+2], pal[j*3+1], pal[j*3]] for j in range(256)), []))   # BGR
        assert len(h) == hdr_each
        headers += h
    open(fn, 'wb').write(headers + bits)

os2_ico([16, 20, 32, 40, 48], 'wifimon.ico')
big = art(256); big.save('wifimon-256.png')
prev = Image.new('RGBA', (300, 70), (0xc0,0xc0,0xc0,255))
x = 6
for S in (16, 20, 32, 40, 48):
    prev.alpha_composite(art(S), (x, 10)); x += S + 14
prev.save('preview.png')
print(len(open('wifimon.ico','rb').read()))
