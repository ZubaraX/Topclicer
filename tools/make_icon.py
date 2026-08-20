"""Generates desktop/res/app.ico - a rounded indigo tile with a cursor glyph."""
import os
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(__file__), "..", "desktop", "res", "app.ico")
SIZES = [16, 24, 32, 48, 64, 128, 256]
SS = 4  # supersampling factor

A = (79, 124, 255)    # accent start
B = (139, 92, 246)    # accent end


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


def cursor(size):
    """White mouse pointer polygon, normalized to a unit square."""
    pts = [
        (0.335, 0.175), (0.335, 0.800), (0.463, 0.672), (0.556, 0.862),
        (0.652, 0.815), (0.560, 0.628), (0.735, 0.610),
    ]
    return [(x * size, y * size) for x, y in pts]


def frame(px_size):
    s = px_size * SS
    base = gradient(s)

    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, s - 1, s - 1], radius=int(s * 0.22), fill=255)

    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    img.paste(base, (0, 0), mask)

    d = ImageDraw.Draw(img)
    # soft shadow under the pointer, then the pointer itself
    shadow = [(x + s * 0.018, y + s * 0.018) for x, y in cursor(s)]
    d.polygon(shadow, fill=(20, 24, 40, 90))
    d.polygon(cursor(s), fill=(255, 255, 255, 255))

    return img.resize((px_size, px_size), Image.LANCZOS)


def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    frames = [frame(s) for s in SIZES]
    frames[-1].save(OUT, format="ICO", sizes=[(s, s) for s in SIZES])
    print("written:", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
