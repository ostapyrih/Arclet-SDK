"""The palette of a game with models: the colours its textures and materials get in light and shade.

The canvas shows 256 colours. A cube of even steps leaves a handful for the brown of a crate, so
the 240 after the sixteen for sprites and text are chosen for what the game really shows."""
SHADES = [n / 100 for n in (100, 92, 84, 76, 68, 60, 52, 44, 36, 28, 20, 12)]


def cells(sources):
    """What the light makes of the colours, in the 4-bit steps in which the engine looks them up."""
    found = {}
    for colors in sources:
        total = sum(colors.values())
        for color, count in colors.items():
            for shade in SHADES:
                rgb = tuple(int(c * shade) for c in color)
                sums = found.setdefault(tuple(c >> 4 for c in rgb), [0, 0, 0, 0])
                weight = count / total
                for i in range(3):
                    sums[i] += rgb[i] * weight
                sums[3] += weight
    # The root keeps a small bright part from losing to a large field.
    return [((r / w, g / w, b / w), w ** .5) for _, (r, g, b, w) in sorted(found.items())]


def mean(box):
    total = sum(w for _, w in box)
    return tuple(sum(c[i] * w for c, w in box) / total for i in range(3))


def spread(box):
    """How badly one colour stands for a box, and along which channel."""
    if len(box) < 2:
        return 0, 0
    middle = mean(box)
    by = [scale * sum(w * (c[i] - middle[i]) ** 2 for c, w in box) for i, scale in enumerate((3, 4, 2))]
    return max(by), by.index(max(by))


def choose(sources, count):
    boxes = [(spread(box), box) for box in [cells(sources)] if box]
    while boxes and len(boxes) < count:
        at = max(range(len(boxes)), key=lambda i: (boxes[i][0][0], -i))
        (size, axis), box = boxes[at]
        if not size:
            break
        box = sorted(box, key=lambda cell: (cell[0][axis], cell[0]))
        middle = mean(box)[axis]
        cut = max(1, min(len(box) - 1, sum(c[axis] <= middle for c, _ in box)))
        boxes[at:at + 1] = [(spread(part), part) for part in (box[:cut], box[cut:])]
    colors = list(dict.fromkeys(tuple(round(v) for v in mean(box)) for _, box in boxes))
    # Room that is left goes to an even cube: what is see-through mixes colours.
    steps = (0, 51, 102, 153, 204, 255)
    for color in ((r, g, b) for r in steps for g in steps for b in steps):
        if len(colors) >= count:
            break
        if color not in colors:
            colors.append(color)
    return (colors + [(255, 255, 255)] * count)[:count]
