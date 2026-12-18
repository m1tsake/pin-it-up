"""Render the Pin it up artwork to a multi-size ICO (requires Pillow)."""
from math import cos, radians, sin
from pathlib import Path

from PIL import Image, ImageDraw


HERE = Path(__file__).resolve().parent
SIZE = 1024
SCALE = SIZE / 32


def point(x, y):
    return round(x * SCALE), round(y * SCALE)


def tilt(x, y):
    angle = radians(41)
    u, v = x - 16, y - 16
    return point(16 + u * cos(angle) - v * sin(angle),
                 16 + u * sin(angle) + v * cos(angle))


art = Image.new("RGBA", (SIZE, SIZE))
draw = ImageDraw.Draw(art)
draw.rounded_rectangle((*point(1.5, 1.5), *point(30.5, 30.5)),
                       radius=round(7 * SCALE), fill="#2460DB")

# One solid silhouette so the head, shoulder and point remain legible at 16 px.
pin = [
    (11.3, 7.4), (20.7, 7.4), (21.3, 8.0), (21.3, 9.4),
    (20.7, 10.0), (18.6, 10.0), (18.6, 14.5), (21.2, 17.0),
    (21.2, 18.7), (17.0, 18.7), (17.0, 23.2), (16.0, 25.3),
    (15.0, 23.2), (15.0, 18.7), (10.8, 18.7), (10.8, 17.0),
    (13.4, 14.5), (13.4, 10.0), (11.3, 10.0), (10.7, 9.4), (10.7, 8.0),
]
draw.polygon([tilt(x, y) for x, y in pin], fill="#FFFFFF")

# Keep the resource small while providing a sharp icon at common tray DPI sizes.
icon = art.resize((256, 256), Image.Resampling.LANCZOS)
icon.save(HERE / "pin.ico", sizes=[(n, n) for n in (16, 20, 24, 32, 48, 64, 256)])
