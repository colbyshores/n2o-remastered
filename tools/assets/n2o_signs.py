"""The signs of the face buttons for controllers other than the PS1's, drawn here: A B X Y of a 3DS and of an Xbox controller.

One square texture of 4 x 4 cells, which n2o_core/src/game/flat.c reads. Columns: the button that stands where the PS1 has
triangle, square, circle, cross. Rows: 3DS in text, 3DS on a page's pill, Xbox in text, Xbox on a pill. All have the colours of
the real buttons, whatever the colour of the text around them; those in text are on a flat disc, those on pills on a shaded one.
A disc fills 15/16 of its cell from the upper left corner; the rest keeps mipmaps from mixing neighbours."""
import numpy as np

CELLS = 4
LETTERS = ("XYAB", "YXBA")                                      # 3DS, Xbox: by place, not by name
RED, YELLOW, BLUE, GREEN = (240, 72, 64), (250, 205, 40), (72, 150, 255), (72, 210, 90)
COLORS = ({"A": RED, "B": YELLOW, "X": BLUE, "Y": GREEN}, {"A": GREEN, "B": RED, "X": BLUE, "Y": YELLOW})
HALF_STROKE = {False: 0.15, True: 0.13}                         # of the disc's radius; in text, on a pill
# On the 3DS a sign is drawn 15 pixels wide. In a cell of 16 it is that, pixel by pixel: ETC1A4 has two colours for 4 x 4
# pixels, too few for a letter on a disc, and yellow became olive.
SIDE_3DS = CELLS * 16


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


def _cell(size, letter, color, shaded):
    """RGBA of one sign; shaded: the one for a pill."""
    radius = size * 15 / 32
    at = (np.arange(size) + 0.5) / radius - 1
    x, y = np.meshgrid(at, at)
    r = np.hypot(x, y)
    edge = 1.0 / radius                                         # one pixel, over which everything fades

    def within(d):
        return np.clip(0.5 - d / edge, 0, 1)[..., None]

    ink, half = np.array(color, float), HALF_STROKE[shaded]
    if not shaded:
        disc, rim = np.full((size, size, 3), 24.0), ink * 0.6 + np.zeros((size, size, 3))
    else:
        light = np.clip(-(x + y) / 2.4 + 0.5, 0, 1)[..., None]  # from above left, like the original's pills
        disc, rim = 14 + 46 * light ** 2 + np.zeros(3), 48 + 130 * light + np.zeros(3)
    rgb = rim + (disc - rim) * within(r - 0.88)
    d = _distance(x, y, letter)
    rgb = rgb * (1 - 0.8 * within(d - half - 0.07))             # a dark edge, so that the letter stays clear when small
    rgb = rgb + (ink - rgb) * within(d - half)
    return np.dstack([rgb, 255 * within(r - 1.0)[..., 0]]).round().clip(0, 255).astype(np.uint8)


def sheet(size):
    """RGBA, size x size."""
    cell = size // CELLS
    rows = [np.hstack([_cell(cell, c, COLORS[s][c], pill) for c in LETTERS[s]]) for s in range(2) for pill in (False, True)]
    return np.vstack(rows)
