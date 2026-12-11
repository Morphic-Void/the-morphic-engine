"""Extract the approved raster artwork without redrawing the emblem or lettering.

Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE.txt in repository root)
Authors: Ritchie Brannan / OpenAI Codex
Created: 11 Dec 2026
"""

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


ROOT = Path(__file__).resolve().parent


def filter_mask(mask: np.ndarray, size: int, expand: bool) -> np.ndarray:
    image = Image.fromarray((mask.astype(np.uint8) * 255))
    kernel = ImageFilter.MaxFilter(size) if expand else ImageFilter.MinFilter(size)
    return np.asarray(image.filter(kernel), dtype=np.float32) / 255.0


def blur(values: np.ndarray, radius: float) -> np.ndarray:
    extent = int(np.ceil(radius * 3.0))
    offsets = np.arange(-extent, (extent + 1))
    kernel = np.exp(-(offsets * offsets) / (2.0 * radius * radius))
    kernel /= kernel.sum()
    result = values.copy()
    for axis in (0, 1):
        padding = [(0, 0), (0, 0)]
        padding[axis] = (extent, extent)
        padded = np.pad(result, padding, mode="edge")
        result = np.zeros_like(result)
        for index, weight in enumerate(kernel):
            selection = [slice(None), slice(None)]
            selection[axis] = slice(index, (index + values.shape[axis]))
            result += padded[tuple(selection)] * weight
    return result


def extract_region(image: Image.Image, box: tuple[int, int, int, int], emblem: bool) -> Image.Image:
    rgb = np.asarray(image.crop(box), dtype=np.float32) / 255.0
    bright = np.max(rgb, axis=2)
    violet = rgb[:, :, 2] - ((rgb[:, :, 0] + rgb[:, :, 1]) / 2.0)
    mask = (bright > (70.0 / 255.0))
    if emblem:
        mask |= (violet > (17.0 / 255.0))
        connected = Image.fromarray(mask.astype(np.uint8) * 255).copy()
        ImageDraw.floodfill(connected, (400, 190), 128)
        mask = (np.asarray(connected) == 128)
        # The folded M has no enclosed transparent holes. Preserve its dark inner fold.
        outside = Image.fromarray(np.pad((mask.astype(np.uint8) * 255), 1)).copy()
        ImageDraw.floodfill(outside, (0, 0), 128)
        mask |= (np.asarray(outside)[1:-1, 1:-1] == 0)

    # Edge colour comes from the nearest solid artwork/background neighbourhood.
    # Interior pixels remain unchanged; only antialias coverage is reconstructed.
    interior = filter_mask(mask, 5, False)
    exterior = 1.0 - filter_mask(mask, 5, True)
    foreground_samples = interior if emblem else mask.astype(np.float32)
    foreground_weight = blur(foreground_samples, 3.0)
    background_weight = blur(exterior, 3.0)
    foreground = np.stack([
        blur((rgb[:, :, channel] * foreground_samples), 3.0) / np.maximum(foreground_weight, 0.001)
        for channel in range(3)
    ], axis=2)
    background = np.stack([
        blur((rgb[:, :, channel] * exterior), 3.0) / np.maximum(background_weight, 0.001)
        for channel in range(3)
    ], axis=2)
    direction = foreground - background
    alpha = np.clip(
        np.sum(((rgb - background) * direction), axis=2)
        / np.maximum(np.sum((direction * direction), axis=2), 0.001),
        0.0, 1.0,
    )
    alpha[interior > 0.5] = 1.0
    if not emblem:
        alpha[bright > (120.0 / 255.0)] = 1.0
    alpha[exterior > 0.5] = 0.0
    alpha[alpha < 0.02] = 0.0
    alpha[alpha > 0.98] = 1.0
    recovered = (rgb - (background * (1.0 - alpha[:, :, None]))) / np.maximum(alpha[:, :, None], 0.001)
    recovered[alpha == 1.0] = rgb[alpha == 1.0]
    recovered[alpha == 0.0] = 0.0
    rgba = np.dstack((np.clip(recovered, 0.0, 1.0), alpha))
    return Image.fromarray(np.uint8(np.rint(rgba * 255.0)))


def prepare() -> dict[str, Image.Image]:
    original = Image.open(ROOT / "source/morphic-startup-approved.png").convert("RGB")
    if original.size != (1672, 941):
        raise ValueError("The extraction regions apply only to the approved 1672 x 941 source.")
    canvas = Image.new("RGBA", original.size)
    emblem = extract_region(original, (500, 170, 1170, 506), True)
    wordmark = extract_region(original, (400, 525, 1276, 706), False)
    canvas.paste(emblem, (500, 170))
    canvas.paste(wordmark, (400, 525))
    emblem = emblem.crop(emblem.getbbox())
    wordmark = wordmark.crop(wordmark.getbbox())
    stacked = canvas.crop(canvas.getbbox())
    parts = {"emblem": emblem, "wordmark": wordmark, "stacked": stacked}
    for name, part in parts.items():
        part.save(ROOT / f"source/morphic-{name}-transparent.png", optimize=True)
    return parts


if __name__ == "__main__":
    parts = prepare()
    board = Image.new("RGB", (1800, 1200), "#15151d")
    board.paste(parts["stacked"], (30, 30), parts["stacked"])
    board.paste(Image.new("RGB", (900, 600), "#dedee5"), (900, 0))
    board.paste(parts["stacked"], (930, 30), parts["stacked"])
    board.paste(parts["emblem"], (100, 750), parts["emblem"])
    board.paste(parts["wordmark"], (900, 800), parts["wordmark"])
    (ROOT / "previews").mkdir(exist_ok=True)
    board.save(ROOT / "previews/extraction-check.png")
    print({name: part.size for name, part in parts.items()})
