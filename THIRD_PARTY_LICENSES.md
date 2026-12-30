# Third-party licences

Last reviewed: 2026-10-31 (Audio integration).

This is the current dependency and licence record for Morphic Engine. It is
provisional while rendering and texture conditioning are being designed. Keep
the linked-component list aligned with the build, and check the contents of
each source or binary release against this record before distribution.

Morphic Engine's own code is MIT licensed under [LICENSE.txt](LICENSE.txt).
Third-party code retains its own terms; this file does not relicense it. A
description or link here is not a substitute for including required licence
texts and notices with a distribution.

## Linked component

| Component | Use | Pin | Licence in source |
| --- | --- | --- | --- |
| [SuiteUTF](https://github.com/Icabod66/SuiteUTF) | Unicode encoding and decoding in engine targets | Git submodule commit `fc51720c5ec3f1c0fd2face660f5fc6919ae1288` | [MIT](external/SuiteUTF/LICENSE.txt) |

SuiteUTF's licence text is present in its submodule checkout. Include its
copyright and licence notice with a binary distribution containing SuiteUTF.

## Shader compiler runtime

Rendering dynamically loads the official SPIR-V-capable DXC `v1.9.2609`
distribution, commit `01b62ad47db7dee3dd33f90e7339cf9e860b3f93`. The
[acquisition tool](tools/acquire_dxc.py) pins the Windows and Linux archive names
and SHA-256 digests. It extracts the package unchanged into
`build/dependencies/dxc`; builds deploy `dxcompiler.dll` or `libdxcompiler.so`
and the package's `LICEN*.txt` files under `dxc-licences`. Retain those Microsoft,
LLVM and MIT notices when redistributing the compiler. DXIL signing/validation
libraries are not required or deployed for the SPIR-V path.

This compiler package is independent of a system-installed Vulkan SDK. No
upstream compiler source or binary has been modified. macOS deployment remains
unselected.

## Audio device runtime

Audio uses material from David Reid's miniaudio 0.11.25, git submodule commit
`9634bedb5b5a2ca38c1ee7108a9358a4e233f14d`. On Windows the private
[`wasapi_output.cpp`](audio/runtime/wasapi_output.cpp) adapts default endpoint
selection, shared initialization, padding and render-buffer handling to the
Windows SDK and Morphic's serviced thread. Windows omits the vendor runtime.

On Linux [`pulse_output.cpp`](audio/runtime/pulse_output.cpp) adapts playback
negotiation, priming, writable demand and drain from the same revision.
Morphic drives libpulse's non-threaded mainloop and generates the PCM.
[`alsa_output.cpp`](audio/runtime/alsa_output.cpp) adapts the same
revision's ALSA parameter sequence, polling, interleaved writes and explicit
restart to libasound and the serviced owner. Both use MIT No Attribution.
Neither desktop Audio module links the miniaudio runtime. Linux
`MorphicTests` retains the pinned adapter and allocation callbacks for
device-free ownership and failure cleanup tests.

The private `audio/runtime/miniaudio_context.inl` derives its context initializer
from that exact upstream revision under MIT No Attribution. It retains native
backend selection and platform setup, while tracking partial acquisition for
failure cleanup. Its provenance and backend dispatch are checked by
`tests/audio/check_vendor.py`. Upstream files and the submodule pin are unchanged.

The [upstream licence](external/miniaudio/LICENSE) offers public domain or MIT
No Attribution; the selected distribution option remains MIT No Attribution.
Windows and Linux Audio builds stage the full licence as
`miniaudio-LICENSE.txt` alongside the module. Keep it with binary distributions.
Native operating-system/driver libraries and Linux audio-session services are
system dependencies, not bundled Audio binaries.

## Vulkan C headers

Rendering and its tests compile against Khronos Vulkan-Headers SDK tag
`vulkan-sdk-1.4.321.0`, commit `2cd90f9d20df57eac214c148f3aed885372ddcfe`.
Run `python tools/acquire_vulkan_headers.py` before building. CMake and MSBuild
verify the local installation. Distributions containing the headers must retain
`LICENSE.md` and the Apache-2.0 and MIT texts in `LICENSES/`. The installed
operating-system Vulkan loader supplies native dispatch on explicit use.
[Acquisition tool](tools/acquire_vulkan_headers.py).

## Pinned sources and tools awaiting build integration

These are selected and pinned, but are not currently linked into Morphic Engine.
The Git submodule revisions are recorded in the repository's Git tree. The
[Vulkan SDK lock](external/vulkan-sdk.lock.json) records the selected external
SDK version and relevant source revisions; it is not installed or enforced by
the builds yet. Its [release notes](https://vulkan.lunarg.com/doc/view/latest/windows/release_notes.html)
identify the source revisions below. Recheck licences and bundled files when
each component is integrated.

| Component | Intended use | Pin | Licence information to retain if distributed |
| --- | --- | --- | --- |
| [Basis Universal](https://github.com/BinomialLLC/basis_universal) | Host KTX2/UASTC LDR encoding and transcoding | Git submodule [tag `v2_50`](https://github.com/BinomialLLC/basis_universal/releases/tag/v2_50), commit `9bebe16726b3a61c8c213eeee3b7cffb462ef34e` | [Apache 2.0](external/basis_universal/LICENSE), [NOTICE](external/basis_universal/NOTICE), and licences for bundled files actually used; the upstream [inventory](external/basis_universal/.reuse/dep5) lists Zstd as BSD 3-Clause. |
| [Vulkan SDK](https://vulkan.lunarg.com/) | Shader tool source reference | Version `1.4.363.0` | The SDK has multiple component licences. Retain notices for components redistributed. |
| [SPIRV-Reflect](https://github.com/KhronosGroup/SPIRV-Reflect) | SPIR-V reflection; runtime or conditioning placement is undecided | Git submodule SDK tag `vulkan-sdk-1.4.363.0`, commit `f3e261fda74ca81b44d1941931c6b7b5fe236d0e` | [Apache 2.0](external/SPIRV-Reflect/LICENSE), if its source or compiled code is redistributed. |

The SDK version pin does not require DXC in a release binary.
Using an SDK during development alone does not make every SDK component part of
a Morphic binary distribution.

## Not selected for integration

- [KTX Software](https://github.com/KhronosGroup/KTX-Software) validation tools
  may be evaluated separately. No KTX library or tool is pinned or linked.

## Maintaining the record

When a component is integrated or updated, record the exact source revision,
which build targets use it, which optional features and bundled files are
compiled, and whether any upstream files were modified. Preserve upstream
copyright and licence notices in redistributed source. Apache 2.0 also requires
prominent change notices on modified files and a readable copy of applicable
upstream NOTICE attributions when distributing derivative works.

For each binary release, provide the full applicable third-party licence texts
and notices in material shipped with the binaries, and verify the list against
the actual linked and bundled components. In particular, check Basis Universal's
bundled code (including Zstd when enabled), SPIRV-Reflect if compiled into
Rendering, and DXC if a compiler binary is packaged. Keep build-only tools and
system-provided libraries distinct from redistributed components.
