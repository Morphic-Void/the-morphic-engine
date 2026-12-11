"""Build the Morphic branding pack from the approved original raster artwork.

Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE.txt in repository root)
Authors: Ritchie Brannan / OpenAI Codex
Created: 11 Dec 2026
"""

import argparse
import hashlib
import json
from PIL import Image, ImageDraw, ImageFont, ImageOps

from prepare_logo import ROOT, prepare


APPROVED_SHA256 = "42c590cba4ca65994fde68509f1492bc3e556ce754843e20526a7f1efe03c7a6"
RESAMPLE = Image.Resampling.LANCZOS
RECORDS: list[dict] = []


def fit(image: Image.Image, width: int, height: int) -> Image.Image:
    scale = min((width / image.width), (height / image.height))
    size = (max(1, round(image.width * scale)), max(1, round(image.height * scale)))
    return image.resize(size, RESAMPLE)


def place(canvas: Image.Image, image: Image.Image, box: tuple[int, int, int, int]) -> tuple[int, int, int, int]:
    left, top, right, bottom = box
    scaled = fit(image, (right - left), (bottom - top))
    x = left + ((right - left - scaled.width) >> 1)
    y = top + ((bottom - top - scaled.height) >> 1)
    canvas.alpha_composite(scaled, (x, y))
    return (x, y, (x + scaled.width), (y + scaled.height))


def save(image: Image.Image, relative: str, purpose: str, limit: int | None = None, **details) -> None:
    destination = ROOT / relative
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.suffix == ".jpg":
        image.convert("RGB").save(destination, quality=95, subsampling=0, optimize=True)
    elif destination.suffix == ".tga":
        image.convert("RGB").save(destination, format="TGA", compression=None)
    else:
        image.save(destination, optimize=True)
    size = destination.stat().st_size
    if (limit is not None) and (size >= limit):
        raise ValueError(f"{relative} exceeds its {limit}-byte upload limit: {size}")
    with Image.open(destination) as check:
        check.load()
        if check.size != image.size:
            raise ValueError(f"Size mismatch for {relative}")
        alpha_range = check.getchannel("A").getextrema() if "A" in check.getbands() else (255, 255)
    RECORDS.append({
        "file": relative, "width": image.width, "height": image.height,
        "bytes": size, "transparent": (alpha_range[0] < 255),
        "purpose": purpose, "upload_limit_bytes_exclusive": limit,
        "sha256": hashlib.sha256(destination.read_bytes()).hexdigest(), **details,
    })


def background(plate: Image.Image, width: int, height: int) -> Image.Image:
    return ImageOps.fit(plate, (width, height), method=RESAMPLE).convert("RGBA")


def compose(plate: Image.Image, art: Image.Image, width: int, height: int,
            box: tuple[int, int, int, int] | None = None) -> tuple[Image.Image, tuple]:
    canvas = background(plate, width, height)
    if box is None:
        box = (round(width * 0.12), round(height * 0.15), round(width * 0.88), round(height * 0.85))
    bounds = place(canvas, art, box)
    return canvas.convert("RGB"), bounds


def avatar(plate: Image.Image, emblem: Image.Image, size: int, transparent: bool = False) -> Image.Image:
    canvas = Image.new("RGBA", (size, size)) if transparent else background(plate, size, size)
    margin = max(1, round(size * 0.12))
    place(canvas, emblem, (margin, margin, (size - margin), (size - margin)))
    return canvas if transparent else canvas.convert("RGB")


def export_layout(plate: Image.Image, art: Image.Image, relative: str,
                  size: tuple[int, int], purpose: str, box=None, limit=None, **details) -> None:
    image, bounds = compose(plate, art, *size, box)
    save(image, relative, purpose, limit, artwork_bounds=bounds, **details)


def font(size: int) -> ImageFont.ImageFont:
    try:
        return ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", size)
    except OSError:
        return ImageFont.load_default(size=size)


def compact_splashes(plate: Image.Image, stacked: Image.Image) -> None:
    for width, height in ((160, 120), (240, 180), (320, 240), (640, 480)):
        margin = width >> 4
        image, bounds = compose(
            plate, stacked, width, height,
            (margin, margin, (width - margin), (height - margin)),
        )
        density_shift = 1 if (width == 640) else 0
        for extension in ("png", "tga"):
            save(
                image, f"startup/compact/morphic-splash-{width}x{height}.{extension}",
                "Compact centred startup splash; display at a fixed size independent of screen resolution",
                artwork_bounds=bounds, density_scale=(1 << density_shift),
                intended_display_size=[(width >> density_shift), (height >> density_shift)],
            )

    board = Image.new("RGB", (832, 340), "#30313b")
    draw = ImageDraw.Draw(board)
    for width, height, x, y, label in (
        (320, 240, 24, 60, "320 x 240 / default"),
        (240, 180, 368, 90, "240 x 180 / smaller"),
        (160, 120, 632, 120, "160 x 120 / smallest"),
    ):
        draw.text((x, 22), label, font=font(16), fill="#f1eff7")
        with Image.open(ROOT / f"startup/compact/morphic-splash-{width}x{height}.png") as image:
            board.paste(image, (x, y))
    (ROOT / "previews").mkdir(exist_ok=True)
    board.save(ROOT / "previews/compact-splashes.png", optimize=True)


def previews() -> None:
    samples = [
        ("Approved original", "source/morphic-startup-approved.png"),
        ("Steam header | 920 x 430", "steam/header-920x430.png"),
        ("Steam vertical | 748 x 896", "steam/vertical-748x896.png"),
        ("Steam library | 600 x 900", "steam/library-capsule-600x900.png"),
        ("YouTube banner | 2560 x 1440", "youtube/banner-2560x1440.png"),
        ("X header | 1500 x 500", "x/header-1500x500.png"),
        ("Twitch banner | 1200 x 480", "twitch/banner-1200x480.png"),
        ("GitHub social preview | 1280 x 640", "github/social-preview-1280x640.jpg"),
        ("Avatar | 512 x 512", "avatars/morphic-512.png"),
        ("Circular avatar preview", "avatars/morphic-512.png"),
        ("Steam small | 462 x 174", "steam/small-462x174.png"),
        ("Transparent full logo", "logos/stacked-1024.png"),
    ]
    board = Image.new("RGB", (1600, 1600), "#101117")
    draw = ImageDraw.Draw(board)
    draw.text((30, 15), "MORPHIC ENGINE / FINAL BRANDING ASSETS", font=font(30), fill="#f1eff7")
    for index, (title, relative) in enumerate(samples):
        x = 25 + ((index % 3) * 525)
        y = 75 + ((index // 3) * 375)
        draw.rounded_rectangle((x, y, (x + 500), (y + 350)), radius=12, fill="#20212a")
        draw.text((x + 15, y + 12), title, font=font(18), fill="#dddbe8")
        sample = Image.open(ROOT / relative).convert("RGBA")
        if title == "Circular avatar preview":
            circle = Image.new("L", sample.size)
            ImageDraw.Draw(circle).ellipse((0, 0, (sample.width - 1), (sample.height - 1)), fill=255)
            sample.putalpha(circle)
        scaled = fit(sample, 470, 285)
        board.paste(scaled, (x + ((500 - scaled.width) >> 1), y + 48 + ((285 - scaled.height) >> 1)), scaled)
    board.save(ROOT / "previews/asset-overview.jpg", quality=92, subsampling=0)

    banner = Image.open(ROOT / "youtube/banner-2560x1440.png").convert("RGB")
    overlay = ImageDraw.Draw(banner)
    overlay.rectangle((509, 509, 2051, 931), outline="#bd94ff", width=4)
    overlay.text((520, 470), "CONSERVATIVE ALL-DEVICE SAFE AREA (preview only)", font=font(22), fill="#d8baff")
    banner.resize((1280, 720), RESAMPLE).save(ROOT / "previews/youtube-safe-area.jpg", quality=92)


def main(compact_only: bool = False) -> None:
    source = ROOT / "source/morphic-startup-approved.png"
    if hashlib.sha256(source.read_bytes()).hexdigest() != APPROVED_SHA256:
        raise ValueError("Approved original hash mismatch; review a changed master before exporting.")
    RECORDS.clear()
    if compact_only:
        manifest_path = ROOT / "manifest.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        RECORDS.extend(record for record in manifest["exports"]
                       if not record["file"].startswith("startup/compact/"))
        plate = Image.open(ROOT / "source/morphic-background.png").convert("RGB")
        stacked = Image.open(ROOT / "source/morphic-stacked-transparent.png").convert("RGBA")
        compact_splashes(plate, stacked)
        manifest["exports"] = RECORDS
        manifest_path.write_text((json.dumps(manifest, indent=2) + "\n"), encoding="utf-8", newline="\n")
        print("Created 8 compact splash exports and a preview; updated the manifest.")
        return

    parts = prepare()
    emblem, wordmark, stacked = (parts[name] for name in ("emblem", "wordmark", "stacked"))
    plate = Image.open(ROOT / "source/morphic-background.png").convert("RGB")
    horizontal = Image.new("RGBA", (1100, 180))
    place(horizontal, emblem, (0, 5, 300, 175))
    place(horizontal, wordmark, (360, 5, 1100, 175))
    horizontal = horizontal.crop(horizontal.getbbox())
    horizontal.save(ROOT / "source/morphic-horizontal-transparent.png", optimize=True)
    parts["horizontal"] = horizontal

    for name, art in parts.items():
        widths = (256, 512, 1024) if name == "emblem" else (256, 512, 1024, 2048)
        for width in widths:
            height = round((art.height * width) / art.width)
            save(art.resize((width, height), RESAMPLE), f"logos/{name}-{width}.png",
                 f"Transparent {name} logo; dark backgrounds recommended for the silver lettering",
                 upscaled=(width > art.width))

    for size in (16, 32, 48, 64, 128, 180, 192, 256, 512, 800, 1024):
        save(avatar(plate, emblem, size), f"avatars/morphic-{size}.png", "Square emblem, safe for circular cropping")
        save(avatar(plate, emblem, size, True), f"web/icon-{size}.png", "Transparent square emblem icon")

    for size in ((1280, 720), (1920, 1080), (2560, 1440), (3840, 2160)):
        original = Image.open(source).convert("RGB")
        image = ImageOps.fit(original, size, method=RESAMPLE)
        save(image, f"startup/morphic-startup-{size[0]}x{size[1]}.png", "Approved startup composition",
             upscaled=(size[0] > original.width))

    for relative, size, art in [
        ("header-920x430.png", (920, 430), stacked),
        ("library-header-920x430.png", (920, 430), stacked),
        ("main-1232x706.png", (1232, 706), stacked),
        ("vertical-748x896.png", (748, 896), stacked),
        ("library-capsule-600x900.png", (600, 900), stacked),
    ]:
        export_layout(plate, art, f"steam/{relative}", size, "Steam product branding")
    export_layout(plate, wordmark, "steam/small-462x174.png", (462, 174),
                  "Steam small capsule: enlarged wordmark for readability", (12, 20, 450, 154))
    save(background(plate, 3840, 1240).convert("RGB"), "steam/library-hero-3840x1240.png",
         "Text-free hero background; combine with the separate library logo")
    library_logo = Image.new("RGBA", (1280, 720))
    place(library_logo, stacked, (60, 30, 1220, 690))
    save(library_logo, "steam/library-logo-1280x720.png", "Transparent Steam library logo overlay")
    save(avatar(plate, emblem, 184), "steam/app-icon-184x184.jpg", "Steam app icon in required JPEG format")
    save(avatar(plate, emblem, 512, True), "steam/shortcut-icon-512x512.png", "Steam shortcut icon")

    save(avatar(plate, emblem, 800), "youtube/avatar-800x800.png", "YouTube profile picture; export size chosen for oversampling", 15_000_000)
    export_layout(plate, horizontal, "youtube/banner-2560x1440.png", (2560, 1440),
                  "YouTube channel banner", (640, 545, 1920, 895), 6_000_000,
                  safe_area=(509, 509, 2051, 931))
    save(avatar(plate, emblem, 150, True), "youtube/watermark-150x150.png", "YouTube video watermark", 1_000_000)
    for size in ((1280, 720), (3840, 2160)):
        export_layout(plate, stacked, f"youtube/thumbnail-{size[0]}x{size[1]}.jpg", size,
                      "Branding thumbnail base; add video-specific material when publishing", limit=50_000_000,
                      upscaled=(size[0] > 1672))

    save(avatar(plate, emblem, 512), "discord/server-icon-512x512.png", "Discord server icon; square export preset")
    save(background(plate, 960, 540).convert("RGB"), "discord/server-banner-960x540.png",
         "Discord server background: no text or logo, top 48 pixels remain quiet")
    save(avatar(plate, emblem, 400), "x/avatar-400x400.png", "X profile picture", 2_000_000)
    export_layout(plate, horizontal, "x/header-1500x500.png", (1500, 500), "X header",
                  (415, 150, 1350, 335), safe_area=(0, 60, 1500, 440))
    save(avatar(plate, emblem, 256), "twitch/avatar-256x256.png", "Twitch profile picture; square export preset", 10_000_000)
    export_layout(plate, horizontal, "twitch/banner-1200x480.png", (1200, 480),
                  "Twitch profile banner, with artwork towards the left", (75, 135, 975, 340))
    export_layout(plate, stacked, "twitch/offline-1920x1080.jpg", (1920, 1080),
                  "16:9 Twitch offline screen")
    save(avatar(plate, emblem, 500), "github/avatar-500x500.png", "GitHub profile picture", 1_000_000)
    export_layout(plate, stacked, "github/social-preview-1280x640.jpg", (1280, 640),
                  "GitHub repository social preview", limit=1_000_000)
    export_layout(plate, stacked, "web/social-card-1200x630.jpg", (1200, 630),
                  "General-purpose 1.91:1 social sharing image; not a universal platform requirement")

    icon = avatar(plate, emblem, 256, True)
    icon_path = ROOT / "web/favicon.ico"
    icon.save(icon_path, sizes=[(size, size) for size in (16, 32, 48, 64, 128, 256)])
    RECORDS.append({"file": "web/favicon.ico", "purpose": "Multi-resolution Windows/web icon",
                    "sizes": [16, 32, 48, 64, 128, 256], "bytes": icon_path.stat().st_size,
                    "sha256": hashlib.sha256(icon_path.read_bytes()).hexdigest()})
    compact_splashes(plate, stacked)
    manifest = {"approved_on": "2026-12-11", "specifications_checked_on": "2026-12-11",
                "approved_source": "source/morphic-startup-approved.png", "approved_sha256": APPROVED_SHA256,
                "native_source_size": [1672, 941], "exports": RECORDS}
    (ROOT / "manifest.json").write_text((json.dumps(manifest, indent=2) + "\n"), encoding="utf-8", newline="\n")
    previews()
    print(f"Created {len(RECORDS)} exports; dimensions, decode and specified file-size limits checked.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compact-only", action="store_true",
                        help="Regenerate only the compact splash textures and their preview/manifest entries.")
    main(compact_only=parser.parse_args().compact_only)
