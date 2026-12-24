"""The signs of the face buttons for controllers other than the PS1's, drawn here: A B X Y of a 3DS and of an Xbox controller.

One square texture of 4 x 4 cells, which n2o_core/src/game/flat.c reads. Columns: the button that stands where the PS1 has
triangle, square, circle, cross. Rows: 3DS in text, 3DS on a page's pill, Xbox in text, Xbox on a pill. Those in text are white
on a dark disc, because text gives them its colour, like the original's; those on pills have the colours of the real buttons.
A disc fills 7/8 of its cell; the rest keeps mipmaps from mixing neighbours."""
import numpy as np

CELLS = 4
LETTERS = ("XYAB", "YXBA")                                      # 3DS, Xbox: by place, not by name
RED, YELLOW, BLUE, GREEN = (240, 72, 64), (250, 205, 40), (72, 150, 255), (72, 210, 90)
COLORS = ({"A": RED, "B": YELLOW, "X": BLUE, "Y": GREEN}, {"A": GREEN, "B": RED, "X": BLUE, "Y": YELLOW})
HALF_STROKE = 0.115                                             # of the disc's radius


def _bowl(x, top, bottom, reach):
    """The round side of a B: straight out, half an ellipse, straight back."""
    a = np.linspace(-np.pi / 2, np.pi / 2, 17)
    middle, half = (top + bottom) / 2, (bottom - top) / 2
    return [(-0.30, top), *((x + reach * np.cos(t), middle + half * np.sin(t)) for t in a), (-0.30, bottom)]


# Lines through points; the disc is the unit circle, y down.
STROKES = {
    "A": [[(-0.42, 0.50), (0.0, -0.52), (0.42, 0.50)], [(-0.27, 0.18), (0.27, 0.18)]],
    "B": [[(-0.30, -0.50), (-0.30, 0.50)], _bowl(0.05, -0.50, -0.02, 0.24), _bowl(0.08, -0.02, 0.50, 0.28)],
    "X": [[(-0.38, -0.48), (0.38, 0.48)], [(0.38, -0.48), (-0.38, 0.48)]],
    "Y": [[(-0.40, -0.50), (0.0, 0.02), (0.40, -0.50)], [(0.0, 0.02), (0.0, 0.50)]],
}


def _distance(x, y, letter):
    """From each point to the letter's lines."""
    best = np.full(x.shape, 9.0)
    for line in STROKES[letter]:
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            dx, dy = bx - ax, by - ay
            t = np.clip(((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            best = np.minimum(best, np.hypot(x - ax - t * dx, y - ay - t * dy))
    return best


def _cell(size, letter, color):
    """RGBA of one sign; color None: the plain one for text."""
    radius = size * 7 / 16
    at = (np.arange(size) + 0.5 - size / 2) / radius
    x, y = np.meshgrid(at, at)
    r = np.hypot(x, y)
    edge = 1.0 / radius                                         # one pixel, over which everything fades

    def within(d):
        return np.clip(0.5 - d / edge, 0, 1)[..., None]

    if color is None:
        disc, rim, ink = np.full((size, size, 3), 40.0), np.full((size, size, 3), 136.0), np.array([255.0] * 3)
    else:
        light = np.clip(-(x + y) / 2.4 + 0.5, 0, 1)[..., None]  # from above left, like the original's pills
        disc, rim, ink = 14 + 46 * light ** 2 + np.zeros(3), 48 + 130 * light + np.zeros(3), np.array(color, float)
    rgb = rim + (disc - rim) * within(r - 0.88)
    d = _distance(x, y, letter)
    rgb = rgb * (1 - 0.8 * within(d - HALF_STROKE - 0.07))      # a dark edge, so that the letter stays clear when small
    rgb = rgb + (ink - rgb) * within(d - HALF_STROKE)
    return np.dstack([rgb, 255 * within(r - 1.0)[..., 0]]).round().clip(0, 255).astype(np.uint8)


def sheet(size):
    """RGBA, size x size."""
    cell = size // CELLS
    rows = [np.hstack([_cell(cell, c, COLORS[s][c] if pill else None) for c in LETTERS[s]]) for s in range(2) for pill in (False, True)]
    return np.vstack(rows)
