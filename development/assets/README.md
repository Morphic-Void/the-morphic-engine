# Morphic Engine branding assets

The original silver-and-violet folded M was approved as the final Morphic Engine
branding on **11 December 2026**. This pack contains 75 exports of that identity.
The earlier alternatives remain in `../branding/` as design history.

Start with the [asset overview](previews/asset-overview.jpg). Upload-ready images
are in the named platform folders; images in `previews/` are review material.
The [manifest](manifest.json) records each export's dimensions, file size, purpose,
transparency, and SHA-256 digest.

## Approved artwork and usage

- [Approved original](source/morphic-startup-approved.png): an unchanged copy of
  `../branding/morphic-startup-concept-01.png`, 1672 x 941 pixels.
- [Emblem](source/morphic-emblem-transparent.png): the folded M alone, 650 x 321.
- [Stacked logo](source/morphic-stacked-transparent.png): the original emblem and
  MORPHIC / ENGINE arrangement, 858 x 521.
- [Wordmark](source/morphic-wordmark-transparent.png): both original lettering
  lines, 858 x 171.
- [Horizontal logo](source/morphic-horizontal-transparent.png): the same emblem
  and lettering arranged beside each other for narrow banners.
- [Background](source/morphic-background.png): a matching, text-free backdrop.

Use the M alone for small icons and avatars. The square exports leave clearance
for circular crops. Use the stacked logo for the main identity and the horizontal
arrangement for narrow headers. The silver lettering is intended for dark
backgrounds; use a supplied opaque composition when a service's background is
unpredictable. Preserve aspect ratios and the silver/violet material treatment.

These are raster assets. Exports larger than the native artwork are resampled;
they do not contain newly resolved detail. There is no vector or 3D master in this
pack. The widescreen startup textures retain the original composition, with less than one
source pixel of vertical cropping to normalize the original to exactly 16:9.

The approved source SHA-256 is:

```text
42c590cba4ca65994fde68509f1492bc3e556ce754843e20526a7f1efe03c7a6
```

## General exports

| Folder | Contents |
| --- | --- |
| `logos/` | Tight transparent emblem at 256, 512 and 1024 pixels wide; stacked, wordmark and horizontal logos at 256, 512, 1024 and 2048 pixels wide. Heights preserve aspect ratio. |
| `avatars/` | Opaque square M icons: 16, 32, 48, 64, 128, 180, 192, 256, 512, 800 and 1024 pixels. |
| `web/` | Transparent square icons at the same sizes; multi-resolution favicon/Windows ICO containing 16, 32, 48, 64, 128 and 256 pixel images; a general-purpose 1200 x 630 social card. |
| `startup/` | Original startup composition at 1280 x 720, 1920 x 1080, 2560 x 1440 and 3840 x 2160. |
| `startup/compact/` | Compact 4:3 splash textures at 160 x 120, 240 x 180, 320 x 240 and 640 x 480, in PNG and uncompressed 24-bit TGA. |

Generic sizes are reusable export presets, not universal requirements for every
service. Tiny raster icons retain the approved shape; a separately authored
pixel-hinted icon would be a future design deliverable.

## Compact startup splash

Use [320 x 240](startup/compact/morphic-splash-320x240.png) as the default small
splash, centred on the screen. The full approved logo is composed for the compact
4:3 canvas, with comfortable margins. This is a brief identity card; it contains
no status text or progress indicator.

| Texture size | Suggested use |
| --- | --- |
| 320 x 240 | Default fixed-size splash |
| 240 x 180 | Smaller optional splash |
| 160 x 120 | Smallest supplied full-logo splash; the ENGINE line is small at this size |
| 640 x 480 | 2x-density source for the same 320 x 240 logical display size |

Choose a display size independently of the monitor's resolution. If the window
uses DPI scaling, keep its logical size fixed and use the 640 x 480 texture at
200% DPI. If fixed physical pixels are preferred, draw the 320 x 240 texture at
1:1. The texture alone does not implement centring or window sizing.

Each size has a matching `.png` and `.tga` file with identical RGB pixels. The
TGA exports are raw 24-bit true-colour, within the format subset documented by
Morphic's TGA decoder. Runtime loading is not exercised by this asset-only task.
See the [comparison at native pixel sizes](previews/compact-splashes.png).

## Steam

| File in `steam/` | Pixels | Use |
| --- | --- | --- |
| `header-920x430.png` | 920 x 430 | Store header capsule |
| `small-462x174.png` | 462 x 174 | Small capsule; wordmark enlarged for legibility |
| `main-1232x706.png` | 1232 x 706 | Main capsule |
| `vertical-748x896.png` | 748 x 896 | Vertical capsule |
| `library-capsule-600x900.png` | 600 x 900 | Library portrait capsule |
| `library-header-920x430.png` | 920 x 430 | Library header |
| `library-hero-3840x1240.png` | 3840 x 1240 | Text-free background for the separate library logo |
| `library-logo-1280x720.png` | 1280 x 720 | Transparent logo overlay |
| `app-icon-184x184.jpg` | 184 x 184 | App icon, JPEG |
| `shortcut-icon-512x512.png` | 512 x 512 | Transparent shortcut icon |

These are Morphic Engine product-branding exports. A game built with Morphic
should use its own product identity for its store capsules. Position the library
logo using Steam's upload preview. Sources checked 11 December 2026:
[store assets](https://partner.steamgames.com/doc/store/assets/standard),
[library assets](https://partner.steamgames.com/doc/store/assets/libraryassets),
[community/client icons](https://partner.steamgames.com/doc/store/assets/community).

## YouTube

| File in `youtube/` | Pixels | Use |
| --- | --- | --- |
| `avatar-800x800.png` | 800 x 800 | Square profile upload, with circular crop clearance |
| `banner-2560x1440.png` | 2560 x 1440 | Channel banner; full logo is inside the central device-safe area |
| `watermark-150x150.png` | 150 x 150 | Transparent video watermark |
| `thumbnail-1280x720.jpg` | 1280 x 720 | Compact branding thumbnail base |
| `thumbnail-3840x2160.jpg` | 3840 x 2160 | Current recommended video-thumbnail dimensions; upscaled branding base |

The banner is under 6 MB and its artwork is inside a conservative central
1542 x 422 rectangle. This is inset from the scaled safe area Google specifies
at the 2048 x 1152 minimum upload size. See the
[safe-area preview](previews/youtube-safe-area.jpg); upload the unannotated banner.
The avatar is an 800-pixel export choice; Google's current guidance specifies
98-pixel display and a 15 MB maximum rather than requiring an 800-pixel upload.
The watermark is under 1 MB. Thumbnail bases can be combined with video-specific
artwork when publishing. Sources checked 11 December 2026:
[channel branding](https://support.google.com/youtube/answer/10456525?hl=en),
[thumbnails](https://support.google.com/youtube/answer/72431?hl=en).

## Other services

| Folder | Files / dimensions | Notes |
| --- | --- | --- |
| `discord/` | Server icon 512 x 512; banner 960 x 540 | Icon size is an export preset. Banner follows Discord's guidance to omit logos/text and keep its top 48 pixels quiet. Server banner availability depends on the server's features. |
| `x/` | Avatar 400 x 400; header 1500 x 500 | Profile image under 2 MB; header artwork avoids the top/bottom 60 pixels and the lower-left avatar area. |
| `twitch/` | Avatar 256 x 256; banner 1200 x 480; offline screen 1920 x 1080 | Banner artwork is weighted left. Avatar and offline dimensions are export presets; the banner size follows Twitch's recommendation. |
| `github/` | Avatar 500 x 500; repository social preview 1280 x 640 | Both files under 1 MB; social preview is JPEG to keep ample headroom. |

Sources checked 11 December 2026:
[Discord banners](https://support.discord.com/hc/en-us/articles/360028716472-Server-Banners),
[X profile/header images](https://help.x.com/en/managing-your-account/common-issues-when-uploading-profile-photo),
[Twitch channel setup](https://help.twitch.tv/s/article/channel-page-setup?language=en_US),
[GitHub profile](https://docs.github.com/en/account-and-profile/reference/profile-reference),
[GitHub social preview](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/customizing-your-repositorys-social-media-preview).

## Regenerating and checking

Use Python with the dependencies in [requirements.txt](requirements.txt):

```text
python -m pip install -r development/assets/requirements.txt
python development/assets/prepare_logo.py
python development/assets/generate_assets.py
```

To regenerate just the compact splash set from the existing source elements:

```text
python development/assets/generate_assets.py --compact-only
```

The commands write only derived assets, previews and the manifest in this folder;
rerunning replaces those outputs. `generate_assets.py` checks the approved master
hash, so a changed master must be reviewed before adopting new extraction regions.
`prepare_logo.py` also produces a light/dark extraction review sheet when run
directly. It is specific to the approved original, not a general background remover.

The transparent artwork is extracted locally from the original pixels with an
alpha matte and antialiased edge colour recovery. Solid interior pixels are
preserved. The horizontal arrangement reuses those extracted elements. All export
resizing uses Lanczos filtering. The empty background was produced using the
built-in image tool; its exact [prompt](source/morphic-background.prompt.txt) and
the original image's [prompt](source/morphic-startup-approved.prompt.txt) are kept
with the sources. The original prompt record retains its historical concept label;
the approval recorded above supersedes that status.

The exporter decodes every saved image, checks dimensions and recorded upload
limits, and writes digests. Final review also checks transparency, icon frames,
banner safe areas, circular avatar clearance, source integrity and text-file line
endings. The preview sheet is for visual review, not a platform upload. No engine
runtime, asset-loader integration, account uploads, commits or pushes are part of
this asset pack.
