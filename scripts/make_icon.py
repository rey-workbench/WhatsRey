"""Build app icons from the brand mark: python3 scripts/make_icon.py <mark.jpg>"""
import sys
from PIL import Image, ImageFilter

src = Image.open(sys.argv[1] if len(sys.argv) > 1 else "assets/brand_mark.jpg").convert("RGB")
r, g, b = src.split()
soft = Image.eval(Image.merge("RGB", (r, g, b)).convert("L"), lambda v: 0)
px, mp = src.load(), soft.load()
for y in range(src.height):
    for x in range(src.width):
        R, G, B = px[x, y]
        mp[x, y] = max(0, min(255, (G - max(R, B) - 40) * 4))
box = soft.getbbox()
mark = soft.crop(box)

S = 1024
bg = Image.new("RGBA", (S, S), (0, 0, 0, 0))

side = 960
scale = side / max(mark.size)
mw, mh = int(mark.width * scale), int(mark.height * scale)
mark = mark.resize((mw, mh), Image.LANCZOS)
green = Image.new("RGBA", (mw, mh), (37, 211, 102, 255))
bg.paste(green, ((S - mw) // 2, (S - mh) // 2), mark)

bg.resize((256, 256), Image.LANCZOS).save("assets/hicolor/256x256/apps/com.rey.whatsrey.png")
bg.save("assets/com.rey.whatsrey.ico", format="ICO", sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)])
