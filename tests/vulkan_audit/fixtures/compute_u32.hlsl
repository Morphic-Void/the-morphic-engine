// Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
// License: MIT (see LICENSE file in repository root)

[[vk::binding(0, 0)]] RWStructuredBuffer<uint> output : register(u0);

[numthreads(64, 1, 1)]
void compute_u32(const uint3 thread_id : SV_DispatchThreadID)
{
    output[thread_id.x] = (3u * thread_id.x) + 7u;
}
