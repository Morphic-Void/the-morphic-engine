
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    data_reconstruction.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Oct 26
//
//  Internal complete values for generated records and bulk data import.

#pragma once

#ifndef SCHEMA_DATA_RECONSTRUCTION_HPP_INCLUDED
#define SCHEMA_DATA_RECONSTRUCTION_HPP_INCLUDED

#include "schema/baked_bulk_data.hpp"

namespace schema::detail
{

struct SReferenceDecoding;

//  One trusted generated record paired by the producer with its canonical
//  resolved type. Keep the source stationary and unedited, separate from
//  the private output. A synchronous decoder must return a fresh detached
//  literal disjoint from all nodes under construction. Discard output on failure.
[[nodiscard]] CNodeKey write_positional_record(CLiveDocument& document, const CResolvedTypes& schema,
    const CTypesIndex type, const CByteConstView record, const SReferenceDecoding* const references,
    const CStringView& name = {}, const unsigned depth_limit = UINT32_MAX) noexcept;

[[nodiscard]] bool reconstruct_bulk_records(CLiveDocument& document, const CResolvedTypes& schema,
    const CNodeKey entry, const CTypesIndex type, const std::uint8_t* const bytes,
    const std::uint32_t count, EBulkDataLoadReason& reason,
    const unsigned depth_limit = UINT32_MAX) noexcept;

}   // namespace schema::detail

#endif // SCHEMA_DATA_RECONSTRUCTION_HPP_INCLUDED
