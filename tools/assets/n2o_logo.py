"""The title's logo and the icon, from the pictures in art/. Neither comes from the disc.

The logo is drawn 160 x 90 on the original's picture of 240 lines (title_build in n2o_core/src/game/menu.c). The square textures
of the other pictures would blur it: stored 1:1 but drawn 16:9, one axis is always filtered twice as much as it needs. So it has
a texture of its own shape: on Linux the art as it is, with mipmaps, on the 3DS the pixels of the screen, one to one, without."""
from pathlib import Path

import numpy as np
from PIL import Image

ART = Path(__file__).resolve().parents[2] / "art"
LOGO, ICON = ART / "logo.png", ART / "icon.png"
REGION = (166, 36, 1606, 846)           # 16:9 around what is not clear in logo.png
DRAWN = (160, 90)
SHEET_3DS = (256, 128)
SHEET_LINUX = (1440, 816)               # halves four times


def resized(rgba, width, height):
    """Lanczos on premultiplied colour, so that clear pixels, whatever their colour, do not bleed in."""
    a = np.asarray(rgba, np.float32) / 255
    a = np.dstack([a[..., :3] * a[..., 3:], a[..., 3]])
    out = np.dstack([np.asarray(Image.fromarray(a[..., c]).resize((width, height), Image.Resampling.LANCZOS)) for c in range(4)])
    alpha = np.clip(out[..., 3:], 0, 1)
    rgb = np.where(alpha > 1 / 512, out[..., :3] / np.maximum(alpha, 1 / 512), 0)
    return (np.dstack([np.clip(rgb, 0, 1), alpha]) * 255).round().astype(np.uint8)


def logo():
    """RGBA of REGION. The file's solid parts are 250 to 254 and its clear ones up to 3."""
    a = np.asarray(Image.open(LOGO).convert("RGBA").crop(REGION)).copy()
    cover = (a[..., 3].astype(np.float32) - 4) * (255 / 245)
    a[..., 3] = np.clip(cover, 0, 255).round().astype(np.uint8)
    return a


def sheet(target):
    """(RGBA, (u, v) of the logo's far corner). The clear part has the outline's colour: filters and ETC1 mix neighbours."""
    width, height = SHEET_LINUX if target == "linux" else SHEET_3DS
    art = logo() if target == "linux" else resized(logo(), *DRAWN)
    h, w = art.shape[:2]
    edge = art[..., :3][art[..., 3] > 250]
    border = np.median(edge[(edge[:, 2] > 180) & (edge[:, 0] < 60)], 0).astype(np.uint8)
    out = np.zeros((height, width, 4), np.uint8)
    out[..., :3] = border
    out[:h, :w] = np.where(art[..., 3:] > 8, art, np.append(border, 0).astype(np.uint8))
    return out, (w / width, h / height)


def icon(side):
    return resized(Image.open(ICON).convert("RGBA"), side, side)


if __name__ == "__main__":              # n2o_logo.py SIDE OUT.png: the icon of the 3DS builds
    import sys
    Image.fromarray(icon(int(sys.argv[1]))[..., :3]).save(sys.argv[2])
