"""Generates the Android launcher icons (legacy + adaptive foreground)."""
import os
from PIL import Image, ImageDraw

RES = os.path.join(os.path.dirname(__file__), "..", "mobile", "app", "src", "main", "res")
SS = 4

A = (79, 124, 255)
B = (139, 92, 246)

DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}


def gradient(size):
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            t = (x + y) / (2.0 * (size - 1))
            px[x, y] = (
                int(A[0] + (B[0] - A[0]) * t),
                int(A[1] + (B[1] - A[1]) * t),
                int(A[2] + (B[2] - A[2]) * t),
            )
    return img


def cursor_points(size, scale=1.0, offset=0.0):
    pts = [
        (0.335, 0.175), (0.335, 0.800), (0.463, 0.672), (0.556, 0.862),
        (0.652, 0.815), (0.560, 0.628), (0.735, 0.610),
    ]
    out = []
    for x, y in pts:
        cx = 0.5 + (x - 0.5) * scale
        cy = 0.5 + (y - 0.5) * scale
        out.append(((cx + offset) * size, (cy + offset) * size))
    return out


def legacy(px_size, round_icon=False):
    s = px_size * SS
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    mask = Image.new("L", (s, s), 0)
    d = ImageDraw.Draw(mask)
    if round_icon:
        d.ellipse([0, 0, s - 1, s - 1], fill=255)
    else:
        d.rounded_rectangle([0, 0, s - 1, s - 1], radius=int(s * 0.22), fill=255)
    img.paste(gradient(s), (0, 0), mask)

    dr = ImageDraw.Draw(img)
    dr.polygon(cursor_points(s, 0.86, 0.012), fill=(20, 24, 40, 90))
    dr.polygon(cursor_points(s, 0.86), fill=(255, 255, 255, 255))
    return img.resize((px_size, px_size), Image.LANCZOS)


def foreground(px_size):
    """Adaptive foreground: glyph inside the 66% safe zone, transparent around."""
    s = px_size * SS
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.polygon(cursor_points(s, 0.56, 0.010), fill=(20, 24, 40, 80))
    dr.polygon(cursor_points(s, 0.56), fill=(255, 255, 255, 255))
    return img.resize((px_size, px_size), Image.LANCZOS)


def main():
    for name, factor in DENSITIES.items():
        folder = os.path.join(RES, "mipmap-" + name)
        os.makedirs(folder, exist_ok=True)
        base = int(48 * factor)
        legacy(base).save(os.path.join(folder, "ic_launcher.png"))
        legacy(base, round_icon=True).save(os.path.join(folder, "ic_launcher_round.png"))
        foreground(int(108 * factor)).save(os.path.join(folder, "ic_launcher_fg.png"))
        print("mipmap-%s: %dpx" % (name, base))

    anydpi = os.path.join(RES, "mipmap-anydpi-v26")
    os.makedirs(anydpi, exist_ok=True)
    adaptive = (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
        '    <background android:drawable="@drawable/ic_launcher_bg" />\n'
        '    <foreground android:drawable="@mipmap/ic_launcher_fg" />\n'
        "</adaptive-icon>\n"
    )
    for f in ("ic_launcher.xml", "ic_launcher_round.xml"):
        with open(os.path.join(anydpi, f), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(adaptive)

    bg = (
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<shape xmlns:android="http://schemas.android.com/apk/res/android" android:shape="rectangle">\n'
        '    <gradient android:startColor="#4F7CFF" android:endColor="#8B5CF6" android:angle="315" />\n'
        "</shape>\n"
    )
    with open(os.path.join(RES, "drawable", "ic_launcher_bg.xml"), "w",
              encoding="utf-8", newline="\n") as fh:
        fh.write(bg)

    print("adaptive icons written")


if __name__ == "__main__":
    main()
