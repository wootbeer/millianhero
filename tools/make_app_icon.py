#!/usr/bin/env python3
"""Draws the app icon: a round black bomb with a lit fuse on a sky-blue
rounded square, from plain shapes (no font or picture needed).

    python3 tools/make_app_icon.py

Writes icons/app.png (256 px, the window icon), icons/app.ico
(16 - 256 px) and the Android launcher icons (the square one, and the adaptive
icon's foreground, whose background is ic_launcher_background in
android/app/src/main/res/values). icons/app.res (the .exe icon) is then compiled from the .ico
with llvm-rc; see the commands at the end. Needs Pillow.
"""
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE = 1024  # drawn large, then scaled down


def draw(background=True):
    # Background: a rounded square, sky blue at the top, deeper at the bottom.
    shape = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(shape).rounded_rectangle((16, 16, SIZE - 16, SIZE - 16), radius=180, fill=255)
    gradient = Image.linear_gradient("L").resize((SIZE, SIZE))
    if background:
        image = Image.composite(Image.new("RGBA", (SIZE, SIZE), (20, 70, 190, 255)),
                                Image.new("RGBA", (SIZE, SIZE), (90, 185, 255, 255)), gradient)
    else:
        image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)

    # The bomb: a black ball with a soft highlight, and its cap.
    cx, cy, r = 470, 580, 300
    shadow = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(shadow).ellipse((cx - r + 30, cy - r + 40, cx + r + 30, cy + r + 40), fill=120)
    shadow = shadow.filter(ImageFilter.GaussianBlur(30))
    image = Image.composite(Image.new("RGBA", (SIZE, SIZE), (0, 0, 40, 255)), image, shadow)
    d = ImageDraw.Draw(image)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(22, 22, 30, 255))
    shine = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(shine).ellipse((cx - 190, cy - 210, cx - 40, cy - 90), fill=200)
    shine = shine.filter(ImageFilter.GaussianBlur(28))
    image = Image.composite(Image.new("RGBA", (SIZE, SIZE), (200, 210, 235, 255)), image, shine)
    d = ImageDraw.Draw(image)
    # The cap, tilted toward the fuse.
    cap = [(cx + 120, cy - 300), (cx + 250, cy - 200), (cx + 200, cy - 140), (cx + 70, cy - 240)]
    d.polygon(cap, fill=(70, 70, 82, 255))

    # The fuse: a thick curve from the cap, then the spark.
    fuse = [(cx + 165, cy - 255), (cx + 215, cy - 330), (cx + 280, cy - 370), (cx + 345, cy - 365)]
    d.line(fuse, fill=(235, 215, 170, 255), width=30, joint="curve")
    sx, sy = cx + 360, cy - 365
    glow = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(glow).ellipse((sx - 120, sy - 120, sx + 120, sy + 120), fill=255)
    glow = glow.filter(ImageFilter.GaussianBlur(45))
    image = Image.composite(Image.new("RGBA", (SIZE, SIZE), (255, 170, 30, 255)), image, glow)
    d = ImageDraw.Draw(image)
    star = []
    import math
    for i in range(16):
        a = math.pi * 2 * i / 16
        rr = 95 if i % 2 == 0 else 38
        star.append((sx + rr * math.cos(a), sy + rr * math.sin(a)))
    d.polygon(star, fill=(255, 240, 120, 255))
    d.ellipse((sx - 26, sy - 26, sx + 26, sy + 26), fill=(255, 255, 230, 255))

    if background:
        image.putalpha(ImageChops.multiply(image.getchannel("A"), shape))
    return image


def main():
    icons = Path(__file__).resolve().parent.parent / "icons"
    icons.mkdir(exist_ok=True)
    image = draw()
    image.resize((256, 256), Image.LANCZOS).save(icons / "app.png")
    image.resize((256, 256), Image.LANCZOS).save(
        icons / "app.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    res = icons.parent / "android" / "app" / "src" / "main" / "res"
    image.resize((144, 144), Image.LANCZOS).save(res / "mipmap-xxhdpi" / "ic_launcher.png")
    # The adaptive icon's foreground: 108 dp, of which the launcher shows the middle 72 dp at
    # most, so the bomb goes in the middle two thirds.
    foreground = Image.new("RGBA", (432, 432), (0, 0, 0, 0))
    bomb = draw(background=False).resize((300, 300), Image.LANCZOS)
    foreground.alpha_composite(bomb, (66, 66))
    foreground.save(res / "drawable-nodpi" / "ic_launcher_foreground.png")
    print("Wrote icons/app.png, icons/app.ico and the Android icons. For icons/app.res:")
    print('  cd icons && printf \'1 ICON "app.ico"\\n\' > app.rc && llvm-rc /FO app.res app.rc && rm app.rc')


if __name__ == "__main__":
    main()
