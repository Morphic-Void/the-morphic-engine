# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
#
# Review private context and playback cleanup whenever the pinned source changes.

import hashlib
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = (root / "external/miniaudio/miniaudio.h").read_text(encoding="utf-8")
signature = "MA_API ma_result ma_context_init(const ma_backend backends[], ma_uint32 backendCount, const ma_context_config* pConfig, ma_context* pContext)\n{"
start = source.index(signature)
end = source.index("\nMA_API ma_result ma_context_uninit(", start)
initializer = source[start:end].rstrip()
expected = "07161a4908d6e2bc7333a591810c1583422c28f2c54f0b1970a547b130128bd5"
if hashlib.sha256(initializer.encode()).hexdigest() != expected:
    raise SystemExit("Pinned miniaudio context initializer changed: review the private acquisition/unwind implementation")
private = (root / "audio/runtime/miniaudio_context.inl").read_text(encoding="utf-8")
# Preserve the actual upstream selection/dispatch sequence, not a separately
# maintained list of preferred backends.
begin = "    for (iBackend = 0; iBackend <= ma_backend_null; ++iBackend)"
finish = "        /* If this iteration was successful, return. */"
if initializer[initializer.index(begin):initializer.index(finish)] != private[private.index(begin):private.index(finish)]:
    raise SystemExit("Private Audio backend preference/dispatch differs from pinned miniaudio")
# Failed playback setup depends on ordering across the backend callbacks,
# device events, converter ownership, worker startup and uninit guard. Pin the
# complete LF-normalised header so changes outside ma_device_init are covered.
header = "ac7af4de748b7e26b777f37e01cee313a308a7296a3eb080e2906b320cc55c89"
if hashlib.sha256(source.encode()).hexdigest() != header:
    raise SystemExit("Pinned miniaudio changed: review Audio playback allocation and partial device teardown")
print("Pinned miniaudio header, context initializer and private backend dispatch match")
