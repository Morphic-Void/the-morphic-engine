
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_report.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Named native-member mappings into owned logical documents; never native object bytes.

#include "runtime/vulkan/audit/vulkan_audit_report.hpp"
#include "schema/values/reference_value.hpp"
#include "runtime/vulkan/audit/vulkan_audit_layout.inl"
#include "runtime/vulkan/vulkan_native_text.hpp"
#include "framework/platform/report.hpp"
#include "data_model/document_parser.hpp"
#include "schema/types/type_compatibility.hpp"
#include "schema/operations/data_operation_internal.hpp"
#include "debug/macros.hpp"
#include <algorithm>
#include <cmath>

namespace rendering::vulkan
{

static const char* audit_label(const EQueryStatus value) noexcept
{
    switch (value)
    {
        case EQueryStatus::success: return "success";
        case EQueryStatus::unsupported: return "unsupported";
        case EQueryStatus::unavailable: return "unavailable";
        case EQueryStatus::not_requested: return "not_requested";
        case EQueryStatus::failed: return "failed";
        case EQueryStatus::limited: return "limited";
    }
    return nullptr;
}

static const char* audit_label(const EQueryKind value) noexcept
{
    switch (value)
    {
        case EQueryKind::bootstrap: return "bootstrap";
        case EQueryKind::devices: return "devices";
        case EQueryKind::properties: return "properties";
        case EQueryKind::features: return "features";
        case EQueryKind::identity: return "identity";
        case EQueryKind::driver: return "driver";
        case EQueryKind::maintenance: return "maintenance";
        case EQueryKind::queues: return "queues";
        case EQueryKind::memory: return "memory";
        case EQueryKind::extensions: return "extensions";
        case EQueryKind::formats: return "formats";
        case EQueryKind::shaders: return "shaders";
        case EQueryKind::surface: return "surface";
        case EQueryKind::image: return "image";
        case EQueryKind::budget: return "budget";
    }
    return nullptr;
}

static const char* audit_label(const EQueryPath value) noexcept
{
    switch (value)
    {
        case EQueryPath::none: return "none";
        case EQueryPath::legacy: return "legacy";
        case EQueryPath::core11: return "core11";
        case EQueryPath::core12: return "core12";
        case EQueryPath::core13: return "core13";
        case EQueryPath::khr: return "khr";
        case EQueryPath::ext: return "ext";
        case EQueryPath::observation: return "observation";
    }
    return nullptr;
}

CByteConstView audit_schema_source() noexcept
{
    static constexpr char source[] =
#include "runtime/vulkan/audit/vulkan_audit_types.inl"
    ;
    return { reinterpret_cast<const std::uint8_t*>(source), (sizeof(source) - 1u), 1u };
}

static CNodeKey append(CLiveDocument& doc, const CNodeKey parent, const CNodeKey value) noexcept
{
    return (parent.is_valid() && value.is_valid() && doc.append_child(parent, value).succeeded()) ? value : CNodeKey{};
}

static CNodeKey object(CLiveDocument& doc, const CNodeKey parent, const char* const name) noexcept
{
    return append(doc, parent, doc.create_object(CStringView{ name }));
}

static CNodeKey value_U8(CLiveDocument& doc, const std::uint8_t value) noexcept { return doc.create_unsigned_integer(value); }
static CNodeKey value_U32(CLiveDocument& doc, const std::uint32_t value) noexcept { return doc.create_unsigned_integer(value); }
static CNodeKey value_U64(CLiveDocument& doc, const std::uint64_t value) noexcept { return doc.create_unsigned_integer(value); }
static CNodeKey value_SIZE(CLiveDocument& doc, const std::size_t value) noexcept
{
    static_assert(sizeof(std::size_t) <= sizeof(std::uint64_t));
    return doc.create_unsigned_integer(static_cast<std::uint64_t>(value));
}
static CNodeKey value_I32(CLiveDocument& doc, const std::int32_t value) noexcept { return doc.create_signed_integer(value); }
static CNodeKey value_I64(CLiveDocument& doc, const std::int64_t value) noexcept { return doc.create_signed_integer(value); }
static CNodeKey value_BOOL(CLiveDocument& doc, const VkBool32 value) noexcept
{
    return (value <= VK_TRUE) ? doc.create_boolean(value != 0u) : CNodeKey{};
}
static CNodeKey value_F32(CLiveDocument& doc, const float value) noexcept
{
    return std::isfinite(value) ? doc.create_floating_point(value) : CNodeKey{};
}

#define AUDIT_BEGIN(Native, Schema) static CNodeKey mapped(CLiveDocument& doc, const Native& source) noexcept { const CNodeKey row = doc.create_array();
#define AUDIT_END() return row; }
#define AUDIT_SCALAR(Member, Kind) \
    if (!append(doc, row, value_##Kind(doc, source.Member)).is_valid()) \
    { \
        return {}; \
    }
#define AUDIT_U8(Member) AUDIT_SCALAR(Member, U8)
#define AUDIT_U32(Member) AUDIT_SCALAR(Member, U32)
#define AUDIT_U64(Member) AUDIT_SCALAR(Member, U64)
#define AUDIT_SIZE(Member) AUDIT_SCALAR(Member, SIZE)
#define AUDIT_I32(Member) AUDIT_SCALAR(Member, I32)
#define AUDIT_I64(Member) AUDIT_SCALAR(Member, I64)
#define AUDIT_BOOL(Member) AUDIT_SCALAR(Member, BOOL)
#define AUDIT_F32(Member) AUDIT_SCALAR(Member, F32)
#define AUDIT_STRUCT(Member, Schema) \
    if (!append(doc, row, mapped(doc, source.Member)).is_valid()) \
    { \
        return {}; \
    }
#define AUDIT_TEXT(Member, Count) \
    static_assert(sizeof(source.Member) == Count); \
    if (!valid_native_string(source.Member) || !append(doc, row, doc.create_string(CStringView{ source.Member })).is_valid()) \
    { \
        return {}; \
    }
#define AUDIT_ARRAY(Member, Kind, Count) \
    { \
        static_assert(std::extent_v<decltype(source.Member)> == Count); \
        const CNodeKey array = append(doc, row, doc.create_array()); \
        for (const auto item : source.Member) \
        { \
            if (!append(doc, array, value_##Kind(doc, item)).is_valid()) \
            { \
                return {}; \
            } \
        } \
    }
#include "runtime/vulkan/audit/vulkan_audit_members.def"
#undef AUDIT_BEGIN
#undef AUDIT_END
#undef AUDIT_SCALAR
#undef AUDIT_U8
#undef AUDIT_U32
#undef AUDIT_U64
#undef AUDIT_SIZE
#undef AUDIT_I32
#undef AUDIT_I64
#undef AUDIT_BOOL
#undef AUDIT_F32
#undef AUDIT_STRUCT
#undef AUDIT_TEXT
#undef AUDIT_ARRAY

class CRow
{
public:
    explicit CRow(CLiveDocument& doc, const CNodeKey row) noexcept : m_doc{ doc }, m_row{ row }, m_ok{ row.is_valid() } {}
    void add(const std::uint64_t value) noexcept { node(m_doc.create_unsigned_integer(value)); }
    void boolean(const bool value) noexcept { node(m_doc.create_boolean(value)); }
    void text(const char* const value) noexcept { node(m_doc.create_string(CStringView{ value ? value : "" })); }
    void signed_value(const std::int32_t value) noexcept { node(m_doc.create_signed_integer(value)); }
    void node(const CNodeKey value) noexcept { m_ok &= append(m_doc, m_row, value).is_valid(); }
    template<typename T> void native(const T& value) noexcept { node(mapped(m_doc, value)); }
    void span(const schema::SCollectionName& target, const std::uint32_t first, const std::uint32_t count) noexcept
    {
        if (count)
        {
            node(schema::write_reference(m_doc, CStringView{ target.name }, static_cast<std::int64_t>(first), count));
        }
        else node(schema::write_reference(m_doc, schema::EReferenceMarker::empty));
    }
    bool valid() const noexcept { return m_ok; }
private:
    CLiveDocument& m_doc;
    const CNodeKey m_row;
    bool m_ok;
};

static CNodeKey collection(CLiveDocument& doc, const CNodeKey data, const schema::SCollectionName& target) noexcept
{
    return append(doc, object(doc, object(doc, data, target.type), target.name), doc.create_array(CStringView{ "data" }));
}

bool author_audit(const SAuditFacts& facts, const SAuditProvenance& provenance, CLiveDocument& doc) noexcept
{
    const char* const platform_status = audit_label(provenance.platform_status);
    if (!platform_status || !provenance.owner || !provenance.capture ||
        !document_parser::parse(audit_schema_source(), doc).accepted())
    {
        return false;
    }
    const CNodeKey data = object(doc, doc.root(), "data");
    const CNodeKey devices = collection(doc, data, audit_collections::devices);
    const CNodeKey properties = collection(doc, data, audit_collections::properties);
    const CNodeKey features = collection(doc, data, audit_collections::features);
    const CNodeKey heaps = collection(doc, data, audit_collections::heaps);
    const CNodeKey types = collection(doc, data, audit_collections::memory_types);
    std::uint32_t heap_first{}, type_first{};
    for (std::size_t n = 0u; n < facts.devices.size(); ++n)
    {
        const SAuditDevice& device = facts.devices[n];
        if (!device.id || (device.memory.memoryHeapCount > VK_MAX_MEMORY_HEAPS) ||
            (device.memory.memoryTypeCount > VK_MAX_MEMORY_TYPES))
        {
            return false;
        }
        CRow row{ doc, append(doc, devices, doc.create_array()) };
        row.add(device.id); row.add(device.effective_api); row.boolean(device.baseline);
        row.span(audit_collections::properties, (device.id - 1u), 1u);
        row.span(audit_collections::features, (device.id - 1u), 1u);
        row.boolean(device.identity_queried); row.native(device.identity);
        row.boolean(device.drm_queried); row.native(device.drm);
        row.boolean(device.pci_queried); row.native(device.pci);
        row.boolean(device.driver_queried); row.native(device.driver);
        row.boolean(device.maintenance_queried); row.boolean(device.maintenance);
        row.boolean(device.khr_maintenance); row.boolean(device.ext_maintenance); row.boolean(device.swapchain);
        row.boolean(device.khr_dependencies); row.boolean(device.ext_dependencies);
        row.boolean(device.google_hlsl); row.boolean(device.google_user_type); row.boolean(device.non_semantic);
        row.boolean(device.spirv14); row.boolean(device.float_controls);
        row.span(audit_collections::queues, device.queue_first, device.queue_count);
        row.span(audit_collections::heaps, heap_first, device.memory.memoryHeapCount);
        row.span(audit_collections::memory_types, type_first, device.memory.memoryTypeCount);
        row.span(audit_collections::extensions, device.extension_first, device.extension_count);
        row.span(audit_collections::formats, device.format_first, device.format_count);
        if (!row.valid() || !append(doc, properties, mapped(doc, device.properties)).is_valid() ||
            !append(doc, features, mapped(doc, device.features)).is_valid())
        {
            return false;
        }
        for (std::uint32_t i = 0u; i < device.memory.memoryHeapCount; ++i)
        {
            if (!append(doc, heaps, mapped(doc, device.memory.memoryHeaps[i])).is_valid())
            {
                return false;
            }
        }
        for (std::uint32_t i = 0u; i < device.memory.memoryTypeCount; ++i)
        {
            if (!append(doc, types, mapped(doc, device.memory.memoryTypes[i])).is_valid())
            {
                return false;
            }
        }
        heap_first += device.memory.memoryHeapCount;
        type_first += device.memory.memoryTypeCount;
    }
    const CNodeKey queues = collection(doc, data, audit_collections::queues);
    for (std::size_t n = 0u; n < facts.queues.size(); ++n)
    {
        const SAuditQueue& queue = facts.queues[n];
        if (!append(doc, queues, mapped(doc, queue.value)).is_valid())
        {
            return false;
        }
    }
    const CNodeKey formats = collection(doc, data, audit_collections::formats);
    for (std::size_t n = 0u; n < facts.formats.size(); ++n)
    {
        const SAuditFormat& format = facts.formats[n];
        CRow row{ doc, append(doc, formats, doc.create_array()) };
        row.add(format.format); row.native(format.value);
        if (!row.valid()) return false;
    }
    const CNodeKey extensions = collection(doc, data, audit_collections::extensions);
    for (std::size_t n = 0u; n < facts.extensions.size(); ++n)
    {
        const SAuditExtension& extension = facts.extensions[n];
        CRow row{ doc, append(doc, extensions, doc.create_array()) };
        row.add(extension.device); row.add(extension.source); row.text(extension.value.extensionName);
        row.add(extension.value.specVersion); row.boolean(extension.enabled);
        if (!row.valid()) return false;
    }
    const CNodeKey layers = collection(doc, data, audit_collections::layers);
    for (std::size_t n = 0u; n < facts.layers.size(); ++n)
    {
        const VkLayerProperties& layer = facts.layers[n];
        CRow row{ doc, append(doc, layers, doc.create_array()) };
        row.text(layer.layerName); row.text(layer.description); row.add(layer.specVersion); row.add(layer.implementationVersion);
        row.boolean((facts.config.diagnostics != EDiagnostics::off) && (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0));
        if (!row.valid()) return false;
    }
    const CNodeKey queries = collection(doc, data, audit_collections::queries);
    for (std::size_t n = 0u; n < facts.queries.size(); ++n)
    {
        const SAuditQuery& query = facts.queries[n];
        const char* const kind = audit_label(query.kind);
        const char* const status = audit_label(query.status);
        const char* const path = audit_label(query.path);
        if (!kind || !status || !path)
        {
            return false;
        }
        CRow row{ doc, append(doc, queries, doc.create_array()) };
        row.add(query.subject); row.text(kind); row.text(status); row.text(path);
        row.boolean(query.has_result); row.signed_value(query.result);
        row.add(static_cast<std::uint32_t>(query.limit)); row.add(query.requested); row.add(query.allowed); row.text(query.diagnostic);
        if (!row.valid()) return false;
    }
    const CNodeKey instance = object(doc, object(doc, object(doc, doc.root(), "instances"), "RenderingAuditHeader"), "rendering_audit");
    const CNodeKey associations = collection(doc, data, audit_collections::associations);
    for (std::size_t n = 0u; n < facts.devices.size(); ++n)
    {
        SAuditAssociation value;
        value.device = facts.devices[n].id;
        if (n < facts.associations.size()) value = facts.associations[n];
        CRow row{ doc, append(doc, associations, doc.create_array()) };
        row.add(value.device);
        row.add(value.adapter);
        row.add(static_cast<unsigned>(value.match));
        const CNodeKey bytes = doc.create_array();
        for (const std::uint8_t byte : value.luid)
        {
            if (!append(doc, bytes, doc.create_unsigned_integer(byte)).is_valid())
            {
                return false;
            }
        }
        row.node(bytes);
        row.add(value.node_mask);
        if (!row.valid()) return false;
    }
    const CNodeKey diagnostics = collection(doc, data, audit_collections::diagnostics);
    for (std::size_t n = 0u; n < facts.diagnostics.records.size(); ++n)
    {
        const SDiagnostic& value = facts.diagnostics.records[n];
        if (!valid_native_string(value.name) || !valid_native_string(value.text))
        {
            return false;
        }
        CRow row{ doc, append(doc, diagnostics, doc.create_array()) };
        row.add(value.severity); row.add(value.type); row.signed_value(value.id); row.text(value.name); row.text(value.text);
        if (!row.valid()) return false;
    }
    // Even empty collections must have been constructed before pruning.
    if (!devices.is_valid() || !properties.is_valid() || !features.is_valid() || !heaps.is_valid() || !types.is_valid() ||
        !queues.is_valid() || !formats.is_valid() || !extensions.is_valid() || !layers.is_valid() || !queries.is_valid() ||
        !associations.is_valid() || !diagnostics.is_valid())
    {
        return false;
    }
    CRow header{ doc, append(doc, instance, doc.create_array(CStringView{ "declaration" })) };
    header.add(1u); header.text("vulkan_device_audit_v1"); header.add(provenance.owner); header.add(provenance.capture);
    header.add(facts.begin_ns); header.add(facts.end_ns); header.text("system_awake_ns"); header.boolean(facts.complete);
    header.text(platform_status); header.add(provenance.platform.platform_instance.value);
    header.add(provenance.platform.capture_id); header.add(provenance.revision);
    header.add(provenance.platform_service_status);
    header.add(static_cast<unsigned>(provenance.provider_status.last_update));
    header.add(static_cast<unsigned>(provenance.provider_status.failure.stage));
    header.add(static_cast<unsigned>(provenance.provider_status.failure.reason));
    header.add(static_cast<unsigned>(provenance.provider_status.failure.domain));
    header.add(provenance.provider_status.failure.native_error);
    header.boolean(provenance.provider_status.in_progress);
    header.add(provenance.provider_status.completed_capture);
    header.add(facts.loader_api); header.add(facts.instance_api); header.add(SObservations::ceiling);
    header.add(static_cast<std::uint32_t>(facts.config.profile)); header.add(static_cast<std::uint32_t>(facts.config.diagnostics));
    header.boolean(facts.enabled_khr); header.boolean(facts.enabled_ext); header.add(facts.native_calls);
    const CNodeKey bounds = doc.create_array();
    CRow limits{ doc, bounds };
    limits.add(facts.limits.attempts); limits.add(facts.limits.devices); limits.add(facts.limits.queues); limits.add(facts.limits.layers);
    limits.add(facts.limits.extensions); limits.add(facts.limits.aggregate_extensions); limits.add(facts.limits.calls);
    header.node(bounds); header.text(facts.library_name); header.text(facts.library_path);
    header.add(facts.bootstrap_calls); header.add(facts.layer_attempts); header.add(facts.global_attempts); header.add(facts.validation_attempts);
    header.add(facts.diagnostics.total); header.add(facts.diagnostics.errors); header.add(facts.diagnostics.truncated);
    header.add(facts.diagnostics.dropped); header.add(facts.diagnostics.invalid_text); header.add(facts.diagnostics.pending);
    header.span(audit_collections::diagnostics, 0u, static_cast<std::uint32_t>(facts.diagnostics.records.size()));
    header.span(audit_collections::devices, 0u, static_cast<std::uint32_t>(facts.devices.size()));
    header.span(audit_collections::layers, 0u, static_cast<std::uint32_t>(facts.layers.size()));
    header.span(audit_collections::extensions, 0u, static_cast<std::uint32_t>(facts.extensions.size()));
    header.span(audit_collections::queries, 0u, static_cast<std::uint32_t>(facts.queries.size()));
    header.span(audit_collections::associations, 0u, static_cast<std::uint32_t>(facts.devices.size()));
    // Empty logical spans have no collection entry in the runtime block.
    CNodeKey group = doc.first_child(data);
    while (group.is_valid())
    {
        const CNodeKey next = doc.next_sibling(group);
        const CNodeKey rows = doc.object_child(doc.first_child(group), CStringView{ "data" });
        if (!doc.child_count(rows) && !doc.erase(group))
        {
            return false;
        }
        group = next;
    }
    return header.valid() && limits.valid();
}

template<typename T>
static bool scalar(const schema::CDataBlockView& view, const schema::CDataValueView& row, const char* const name, T& result) noexcept
{
    schema::CDataValueView value;
    CByteConstView bytes;
    if (!view.member(row, CStringView{ name }, value) || !view.bytes(value, bytes) || (bytes.size() != sizeof(T)))
    {
        return false;
    }
    std::memcpy(&result, bytes.data(), sizeof(T));
    return true;
}

static bool range(const schema::CDataBlockView& view, const schema::CDataValueView& row, const char* const member,
    const schema::SCollectionName& target, schema::SDataRangeView& output) noexcept
{
    schema::CDataValueView value;
    if (!view.member(row, CStringView{ member }, value) || !view.span(value, output) || output.absent)
    {
        return false;
    }
    if (!output.count) return true;
    schema::SDataEntryInfo info;
    return view.entry(output.collection, info) && target.matches(info);
}

static bool audit_text(const schema::CDataBlockView& view, const schema::CDataValueView& row,
    const char* const name, const std::size_t maximum, const bool required = false) noexcept
{
    schema::CDataValueView value;
    schema::SDataTextView text;
    return view.member(row, CStringView{ name }, value) && view.text(value, text) && !text.absent &&
        (text.stored_text.length() < maximum) && (!required || text.stored_text.length()) &&
        native_utf8(text.stored_text.cstring(), text.stored_text.length());
}

static bool finite_limits(const schema::CDataBlockView& view, const schema::CDataValueView& properties) noexcept
{
    schema::CDataValueView limits;
    if (!view.member(properties, CStringView{ "limits" }, limits))
    {
        return false;
    }
    for (const char* const name : { "maxSamplerLodBias", "maxSamplerAnisotropy", "minInterpolationOffset",
        "maxInterpolationOffset", "timestampPeriod", "pointSizeGranularity", "lineWidthGranularity" })
    {
        float value{};
        if (!scalar(view, limits, name, value) || !std::isfinite(value))
        {
            return false;
        }
    }
    for (const char* const name : { "viewportBoundsRange", "pointSizeRange", "lineWidthRange" })
    {
        schema::CDataValueView array;
        if (!view.member(limits, CStringView{ name }, array))
        {
            return false;
        }
        for (std::uint32_t i = 0u; i < 2u; ++i)
        {
            schema::CDataValueView element;
            CByteConstView bytes;
            float value{};
            if (!view.element(array, i, element) || !view.bytes(element, bytes) || (bytes.size() != sizeof(value)))
            {
                return false;
            }
            std::memcpy(&value, bytes.data(), sizeof(value));
            if (!std::isfinite(value)) return false;
        }
    }
    return true;
}

template<std::size_t N>
static bool audit_bytes(const schema::CDataBlockView& view, const schema::CDataValueView& row,
    const char* const name, std::uint8_t (&output)[N]) noexcept
{
    schema::CDataValueView array;
    if (!view.member(row, CStringView{ name }, array))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < N; ++i)
    {
        schema::CDataValueView element;
        CByteConstView bytes;
        if (!view.element(array, i, element) || !view.bytes(element, bytes) || (bytes.size() != 1u))
        {
            return false;
        }
        output[i] = bytes.data()[0];
    }
    return true;
}

static bool current_context(const SAuditProvenance& provenance) noexcept
{
    const platform::reports::SProviderStatus& status = provenance.provider_status;
    // The validated snapshot precedes the final copy status. During replay
    // the same recorded provider state governs reuse of system identities.
    return provenance.platform.capture_id && !status.in_progress &&
        (status.last_update == platform::reports::ELastUpdate::succeeded) &&
        (status.completed_capture == provenance.platform.capture_id);
}

struct SAdapterTable
{
    schema::CDataEntryHandle adapters;
    schema::SDataEntryInfo info;
    bool complete{}, providers{};
    // Each bit denotes a Vulkan device ordinal, including devices with
    // contradictory evidence. The Platform contract bounds the merged table.
    std::uint64_t claims[platform::reports::k_native_limits.adapters_per_backend << 1u]{};
    std::uint64_t conflicts{};

    void resolve(SAuditAssociation* const values, const std::size_t count, const bool inventory_complete) const noexcept
    {
        for (std::size_t i = 0u; i < count; ++i)
        {
            if (conflicts & (UINT64_C(1) << i))
            {
                values[i].match = EAssociation::ambiguous;
                values[i].adapter = 0u;
            }
            else if (!inventory_complete)
            {
                values[i].match = EAssociation::unavailable;
                values[i].adapter = 0u;
            }
        }
    }

    bool open(const schema::CDataBlockView& view) noexcept
    {
        using namespace platform_report_v1;
        adapters = platform::reports::collections::adapters.find(view);
        schema::CDataValueView header, member;
        schema::SDataRangeView inventory, queries;
        PlatformDiscovery discovery{};
        if ((adapters && !view.entry(adapters, info)) || (info.count > std::extent_v<decltype(claims)>) ||
            !view.value(view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), 0u, header) ||
            !scalar(view, header, "discovery", discovery) || !view.member(header, CStringView{ "queries" }, member) ||
            !view.span(member, queries) || !view.member(header, CStringView{ "adapters" }, member) ||
            !view.span(member, inventory) || (inventory.count != info.count))
        {
            return false;
        }
        // A present empty span has no collection entry. Its query still determines coverage.
        if ((discovery != PlatformDiscovery::captured) || inventory.absent)
        {
            return true;
        }
        for (std::uint32_t i = 0u; i < queries.count; ++i)
        {
            schema::CDataValueView row;
            PlatformQueryResult query{};
            if (!view.element(queries, i, row) || !scalar(view, row, "kind", query.kind) ||
                !scalar(view, row, "subject_kind", query.subject_kind) || !scalar(view, row, "status", query.status) ||
                !scalar(view, row, "returned_count", query.returned_count))
            {
                return false;
            }
            if (query.subject_kind != PlatformSubjectKind::report)
            {
                continue;
            }
            if (query.kind == PlatformQueryKind::provider_inventory)
            {
                providers = true;
                complete = platform::reports::collection_coverage(query, info.count) == platform::reports::ECollectionCoverage::complete;
                break;
            }
            if (query.kind == PlatformQueryKind::adapter_output_inventory)
            {
                // The adapter table also contains adapters retained from the core topology.
                complete = (query.status == PlatformQueryStatus::success) && (query.returned_count <= info.count);
                break;
            }
        }
        return true;
    }
};

static bool associate_device(const schema::CDataBlockView& platform, SAdapterTable& table, const std::size_t ordinal,
    const VkPhysicalDeviceIDProperties& properties, const VkPhysicalDeviceDrmPropertiesEXT& drm,
    const bool pci_queried, const VkPhysicalDevicePCIBusInfoPropertiesEXT& pci, SAuditAssociation& value) noexcept
{
    using namespace platform_report_v1;
    using Kind = PlatformNativeIdentityKind;
    if (properties.deviceLUIDValid)
    {
        std::memcpy(value.luid, properties.deviceLUID, sizeof(value.luid));
        value.node_mask = properties.deviceNodeMask;
    }
    const bool device_evidence = table.providers ? (drm.hasPrimary || drm.hasRender || pci_queried) :
        (properties.deviceLUIDValid != VK_FALSE);
    bool comparable = table.complete && (table.info.count || device_evidence);
    std::uint32_t matches{};
    for (std::uint32_t a = 0u; a < table.info.count; ++a)
    {
        schema::CDataValueView adapter;
        schema::SDataRangeView identities;
        std::uint32_t id{};
        if (!platform.value(table.adapters, a, adapter) || !scalar(platform, adapter, "id", id) ||
            !range(platform, adapter, "identities", platform::reports::collections::identities, identities))
        {
            return false;
        }
        bool matching{}, different{};
        for (std::uint32_t i = 0u; i < identities.count; ++i)
        {
            schema::CDataValueView identity;
            PlatformNativeIdentity evidence{};
            if (!platform.element(identities, i, identity) || !scalar(platform, identity, "kind", evidence.kind) ||
                !scalar(platform, identity, "scope", evidence.scope) || !scalar(platform, identity, "permitted_uses", evidence.permitted_uses) ||
                !scalar(platform, identity, "address", evidence.address))
            {
                return false;
            }
            if ((evidence.scope != PlatformIdentityScope::system) || !(evidence.permitted_uses & PlatformIdentityUses::correlation))
            {
                continue;
            }
            const PlatformDeviceAddress& address = evidence.address;
            bool same{};
            if ((evidence.kind == Kind::windows_adapter_luid) && properties.deviceLUIDValid)
            {
                schema::SDataRangeView bytes;
                if (!range(platform, identity, "bytes", platform::reports::collections::bytes, bytes) || (bytes.count != VK_LUID_SIZE))
                {
                    return false;
                }
                same = true;
                for (std::uint32_t b = 0u; b < VK_LUID_SIZE; ++b)
                {
                    schema::CDataValueView byte;
                    std::uint8_t raw{};
                    if (!platform.element(bytes, b, byte) || !scalar(platform, byte, "value", raw))
                    {
                        return false;
                    }
                    same &= raw == value.luid[b];
                }
            }
            else if ((evidence.kind == Kind::drm_primary) && drm.hasPrimary)
            {
                same = (address.major_number == drm.primaryMajor) && (address.minor_number == drm.primaryMinor);
            }
            else if ((evidence.kind == Kind::drm_render) && drm.hasRender)
            {
                same = (address.major_number == drm.renderMajor) && (address.minor_number == drm.renderMinor);
            }
            else if ((evidence.kind == Kind::pci_address) && pci_queried)
            {
                same = (address.domain == pci.pciDomain) && (address.bus == pci.pciBus) &&
                    (address.device == pci.pciDevice) && (address.function_number == pci.pciFunction);
            }
            else continue;
            matching |= same;
            different |= !same;
        }
        comparable &= matching || different;
        if (matching)
        {
            const std::uint64_t bit = UINT64_C(1) << ordinal;
            ++matches;
            if (different || (matches > 1u)) table.conflicts |= bit;
            if (table.claims[a]) table.conflicts |= table.claims[a] | bit;
            table.claims[a] |= bit;
            value.adapter = id;
        }
    }
    if (!comparable) value.adapter = 0u;
    else value.match = matches ? EAssociation::matched : EAssociation::absent;
    return true;
}

bool associate_platform(SAuditFacts& facts, const schema::CDataBlockView& platform, const SAuditProvenance& provenance) noexcept
{
    if (facts.devices.size() > 64u) return false;
    facts.associations = {};
    SAdapterTable table;
    const bool current = current_context(provenance);
    if ((current && !table.open(platform)) || !facts.associations.allocate(facts.devices.size()))
    {
        return false;
    }
    for (std::size_t n = 0u; n < facts.devices.size(); ++n)
    {
        const SAuditDevice& device = facts.devices[n];
        SAuditAssociation value;
        value.device = device.id;
        if ((current && !associate_device(platform, table, n, device.identity, device.drm, device.pci_queried, device.pci, value)) ||
            !facts.associations.push_back(value))
        {
            return false;
        }
    }
    table.resolve(facts.associations.data(), facts.associations.size(), facts.complete);
    return true;
}

// Only these observations cross the extension inventory pass. Validate each
// device's ordinal and owned ranges before allocating from reported counts.
struct SDeviceInput
{
    schema::CDataValueView row;
    std::uint32_t physical_api{}, extension_first{}, extension_count{};
};

struct SOwnedCounts
{
    std::uint32_t queues{}, heaps{}, types{}, formats{};
};

static bool device_ranges(const schema::CDataBlockView& view, const schema::SDataRangeView& devices,
    const std::uint32_t ordinal, const SAuditLimits& limits, const bool complete, SOwnedCounts& totals,
    SDeviceInput& device) noexcept
{
    schema::CDataValueView& row = device.row;
    schema::SDataRangeView properties, features, queues, heaps, types, formats, extensions;
    std::uint32_t id{};
    constexpr std::size_t format_count = std::extent_v<decltype(k_audit_formats)>;
    // limits.valid() has already bounded queues and extensions by their absolute maxima.
    if (!view.element(devices, ordinal, row) || !scalar(view, row, "id", id) || (id != (ordinal + 1u)) ||
        !range(view, row, "properties", audit_collections::properties, properties) ||
        (properties.first != ordinal) || (properties.count != 1u) ||
        !range(view, row, "features", audit_collections::features, features) ||
        (features.first != ordinal) || (features.count != 1u) ||
        !range(view, row, "queues", audit_collections::queues, queues) || (queues.count > limits.queues) ||
        (queues.count && (queues.first != totals.queues)) ||
        !range(view, row, "memory_heaps", audit_collections::heaps, heaps) || (heaps.count > VK_MAX_MEMORY_HEAPS) ||
        (heaps.count && (heaps.first != totals.heaps)) ||
        !range(view, row, "memory_types", audit_collections::memory_types, types) || (types.count > VK_MAX_MEMORY_TYPES) ||
        (types.count && (types.first != totals.types)) ||
        !range(view, row, "formats", audit_collections::formats, formats) || (formats.count > format_count) ||
        (complete && (formats.count != format_count)) || (formats.count && (formats.first != totals.formats)) ||
        !range(view, row, "extensions", audit_collections::extensions, extensions) || (extensions.count > limits.extensions))
    {
        return false;
    }
    totals.queues += queues.count;
    totals.heaps += heaps.count;
    totals.types += types.count;
    totals.formats += formats.count;
    device.extension_first = extensions.first;
    device.extension_count = extensions.count;
    schema::CDataValueView property;
    if (!view.element(properties, 0u, property) || !scalar(view, property, "apiVersion", device.physical_api) ||
        !finite_limits(view, property) || !audit_text(view, property, "deviceName", VK_MAX_PHYSICAL_DEVICE_NAME_SIZE, true))
    {
        return false;
    }
    for (std::uint32_t n = 0u; n < queues.count; ++n)
    {
        schema::CDataValueView queue;
        std::uint32_t count{}, bits{};
        if (!view.element(queues, n, queue) || !scalar(view, queue, "queueCount", count) || !count ||
            !scalar(view, queue, "timestampValidBits", bits) || (bits > 64u))
        {
            return false;
        }
    }
    for (std::uint32_t n = 0u; n < types.count; ++n)
    {
        schema::CDataValueView memory;
        std::uint32_t heap{};
        if (!view.element(types, n, memory) || !scalar(view, memory, "heapIndex", heap) || (heap >= heaps.count))
        {
            return false;
        }
    }
    for (std::uint32_t n = 0u; n < formats.count; ++n)
    {
        schema::CDataValueView format;
        std::uint32_t value{};
        if (!view.element(formats, n, format) || !scalar(view, format, "format", value) || (value != k_audit_formats[n]))
        {
            return false;
        }
    }
    return true;
}

static bool audit_facts(const schema::CDataBlockView& view, const schema::CDataValueView& header,
    const CAssociationReader& association_reader, const SAuditProvenance& provenance) noexcept
{
    constexpr std::uint32_t maximum_devices = 64u;
    schema::SDataRangeView devices, layers, extensions, queries, diagnostics, associations;
    if (!range(view, header, "devices", audit_collections::devices, devices) || devices.first || (devices.count > maximum_devices) ||
        !range(view, header, "layers", audit_collections::layers, layers) || layers.first || (layers.count > 256u) ||
        !range(view, header, "extensions", audit_collections::extensions, extensions) || extensions.first || (extensions.count > 65536u) ||
        !range(view, header, "queries", audit_collections::queries, queries) || queries.first || !queries.count || (queries.count > 1024u) ||
        !range(view, header, "diagnostics", audit_collections::diagnostics, diagnostics) || diagnostics.first || (diagnostics.count > 256u) ||
        !range(view, header, "associations", audit_collections::associations, associations) || associations.first || (associations.count != devices.count))
    {
        return false;
    }
    schema::CDataValueView bounds;
    SAuditLimits limits;
    std::uint32_t calls{}, instance_api{}, ceiling{}, instance_profile{}, validation{};
    std::uint8_t complete{}, enabled_khr{}, enabled_ext{};
    if (!view.member(header, CStringView{ "bounds" }, bounds) ||
        !scalar(view, bounds, "attempts", limits.attempts) || !scalar(view, bounds, "devices", limits.devices) ||
        !scalar(view, bounds, "queues", limits.queues) || !scalar(view, bounds, "layers", limits.layers) ||
        !scalar(view, bounds, "extensions", limits.extensions) || !scalar(view, bounds, "aggregate_extensions", limits.aggregate_extensions) ||
        !scalar(view, bounds, "calls", limits.calls) || !limits.valid() ||
        !scalar(view, header, "native_calls", calls) || (calls > limits.calls) ||
        !scalar(view, header, "inventory_complete", complete) || !scalar(view, header, "instance_api", instance_api) ||
        !scalar(view, header, "application_ceiling", ceiling) || (ceiling != SObservations::ceiling) || (instance_api > ceiling) ||
        !scalar(view, header, "instance_profile", instance_profile) || (instance_profile > 1u) ||
        !scalar(view, header, "validation_mode", validation) || (validation > 2u) ||
        !scalar(view, header, "enabled_khr", enabled_khr) || !scalar(view, header, "enabled_ext", enabled_ext) ||
        (!instance_profile && (enabled_khr || enabled_ext)) ||
        (devices.count > limits.devices) || (layers.count > limits.layers) || (extensions.count > limits.aggregate_extensions))
    {
        return false;
    }
    if (!audit_text(view, header, "library_name", sizeof(SAuditFacts::library_name)) ||
        !audit_text(view, header, "library_path", sizeof(SAuditFacts::library_path)))
    {
        return false;
    }
    for (const char* const name : { "layer_attempts", "global_attempts", "validation_attempts" })
    {
        std::uint32_t attempts{};
        if (!scalar(view, header, name, attempts) || (complete && (attempts > limits.attempts)))
        {
            return false;
        }
    }
    SDeviceInput inputs[maximum_devices];
    SOwnedCounts totals;
    for (std::uint32_t i = 0u; i < devices.count; ++i)
    {
        if (!device_ranges(view, devices, i, limits, (complete != 0u), totals, inputs[i]))
        {
            return false;
        }
    }
    static constexpr const char* extension_names[]{ VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME, VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME,
        VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME,
        VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME,
        VK_GOOGLE_HLSL_FUNCTIONALITY_1_EXTENSION_NAME, VK_GOOGLE_USER_TYPE_EXTENSION_NAME,
        VK_KHR_SHADER_NON_SEMANTIC_INFO_EXTENSION_NAME, VK_KHR_SPIRV_1_4_EXTENSION_NAME, VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME,
        VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME, VK_EXT_PCI_BUS_INFO_EXTENSION_NAME,
        "VK_KHR_win32_surface", "VK_KHR_xcb_surface", VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_EXT_LAYER_SETTINGS_EXTENSION_NAME };
    constexpr unsigned extension_kinds = std::extent_v<decltype(extension_names)>;
    bool advertisements[maximum_devices + 1u][extension_kinds]{}, enabled_names[extension_kinds]{};
    struct SName { std::uint32_t owner, source; CStringView text; bool enabled; };
    TPodVector<SName> names;
    if (!names.allocate(extensions.count)) return false;
    std::uint32_t extension_counts[maximum_devices + 1u]{}, instance_counts[2]{}, previous_owner{};
    for (std::uint32_t i = 0u; i < extensions.count; ++i)
    {
        schema::CDataValueView row, name;
        schema::SDataTextView text;
        std::uint32_t owner{}, source{};
        std::uint8_t enabled{};
        if (!view.element(extensions, i, row) || !scalar(view, row, "device", owner) || (owner > devices.count) ||
            (owner < previous_owner) || !scalar(view, row, "source", source) || (source > 2u) || ((source == 2u) != (owner != 0u)) ||
            !scalar(view, row, "enabled_instance", enabled) || (owner && enabled) ||
            !view.member(row, CStringView{ "name" }, name) || !view.text(name, text) || text.absent ||
            !text.stored_text.length() || (text.stored_text.length() >= VK_MAX_EXTENSION_NAME_SIZE) ||
            !native_utf8(text.stored_text.cstring(), text.stored_text.length()))
        {
            return false;
        }
        previous_owner = owner;
        if (!names.push_back({ owner, source, text.stored_text, (enabled != 0u) }))
        {
            return false;
        }
        // The bootstrap can enable only its presentation and diagnostic extensions.
        // Unknown advertisements remain valid inventory on every reader platform.
        bool selectable{};
        for (unsigned n = 0u; n < extension_kinds; ++n)
        {
            if (text.stored_text == CStringView{ extension_names[n] })
            {
                advertisements[owner][n] = true;
                if (enabled)
                {
                    enabled_names[n] = true;
                    selectable = ((n >= 4u) && (n <= 7u)) || ((n >= 15u) && (n <= 18u));
                }
                break;
            }
        }
        if (enabled && !selectable)
        {
            return false;
        }
        ++extension_counts[owner];
        if (!owner && (++instance_counts[source] > limits.extensions))
        {
            return false;
        }
    }
    if (names.size())
    {
        std::sort(names.data(), (names.data() + names.size()), [](const SName& a, const SName& b)
        {
            if (a.owner != b.owner)
            {
                return a.owner < b.owner;
            }
            const int order = std::strcmp(a.text.cstring(), b.text.cstring());
            return order ? (order < 0) : (a.source < b.source);
        });
        for (std::size_t i = 1u; i < names.size(); ++i)
        {
            // Enablement applies to the name across all advertising sources.
            const SName& prior = names[i - 1u];
            const SName& current = names[i];
            if ((current.owner == prior.owner) && (current.text == prior.text) &&
                ((current.source == prior.source) || (current.enabled != prior.enabled)))
            {
                return false;
            }
        }
    }
    // Replay the creating instance's profile independently of the reader's OS.
    const bool presentation = instance_profile == static_cast<unsigned>(EProfile::presentation);
    const bool win32 = enabled_names[15];
    const bool xcb = enabled_names[16];
    if ((enabled_names[17] != (validation != static_cast<unsigned>(EDiagnostics::off))) ||
        (enabled_names[18] != (validation == static_cast<unsigned>(EDiagnostics::synchronisation))) ||
        (enabled_names[4] != presentation) || (enabled_names[5] != presentation) ||
        ((win32 || xcb) != presentation) || (win32 && xcb) ||
        (enabled_khr != enabled_names[6]) || (enabled_ext != enabled_names[7]) ||
        (presentation && ((!enabled_khr && !enabled_ext) || (enabled_names[6] != advertisements[0][6]) ||
            (enabled_names[7] != advertisements[0][7]))))
    {
        return false;
    }
    std::uint32_t extension_first = extension_counts[0];
    const bool platform_available = (provenance.platform_status == EQueryStatus::success) && current_context(provenance);
    SAuditAssociation calculated_rows[maximum_devices]{};
    SAdapterTable adapters;
    if (platform_available && !adapters.open(view))
    {
        return false;
    }
    std::uint8_t expected[maximum_devices + 1u][16]{}, expected_paths[maximum_devices + 1u][16]{};
    expected[0][1] = expected[0][2] = static_cast<std::uint8_t>(EQueryStatus::success);
    expected_paths[0][1] = static_cast<unsigned>(EQueryPath::observation);
    expected_paths[0][2] = static_cast<unsigned>(EQueryPath::legacy);
    for (std::uint32_t i = 0u; i < devices.count; ++i)
    {
        const SDeviceInput& device = inputs[i];
        const schema::CDataValueView& row = device.row;
        const std::uint32_t id = i + 1u;
        std::uint32_t api{};
        std::uint8_t baseline{}, identity{}, driver{}, maintenance{}, support{}, khr{}, ext{};
        if ((device.extension_count != extension_counts[id]) ||
            (device.extension_count && (device.extension_first != extension_first)) ||
            !scalar(view, row, "effective_api", api) || (api != std::min(instance_api, device.physical_api)) ||
            !scalar(view, row, "baseline", baseline) || (baseline != (api >= VK_API_VERSION_1_1)) ||
            !scalar(view, row, "identity_queried", identity) || (complete && (identity != baseline)) ||
            !scalar(view, row, "driver_queried", driver) || (driver && !baseline) ||
            !scalar(view, row, "maintenance_queried", maintenance) || !scalar(view, row, "maintenance", support) || (support && !maintenance) ||
            !scalar(view, row, "khr_maintenance", khr) || !scalar(view, row, "ext_maintenance", ext) ||
            (complete && (maintenance != (baseline && (khr || ext)))))
        {
            return false;
        }
        schema::CDataValueView native_identity, native_driver;
        VkPhysicalDeviceIDProperties properties{};
        if (!view.member(row, CStringView{ "identity" }, native_identity) ||
            !audit_bytes(view, native_identity, "deviceLUID", properties.deviceLUID) ||
            !scalar(view, native_identity, "deviceNodeMask", properties.deviceNodeMask) ||
            !view.member(row, CStringView{ "driver" }, native_driver) ||
            !audit_text(view, native_driver, "driverName", VK_MAX_DRIVER_NAME_SIZE) ||
            !audit_text(view, native_driver, "driverInfo", VK_MAX_DRIVER_INFO_SIZE))
        {
            return false;
        }
        std::uint8_t valid_luid{};
        if (!scalar(view, native_identity, "deviceLUIDValid", valid_luid))
        {
            return false;
        }
        properties.deviceLUIDValid = valid_luid;
        std::uint8_t drm_queried{}, pci_queried{};
        rendering_audit_v1::VulkanAuditPhysicalDeviceDrmPropertiesEXT nodes{};
        rendering_audit_v1::VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT bus{};
        const std::uint8_t zero[VK_LUID_SIZE]{};
        if ((identity && !baseline) || (valid_luid && !identity) ||
            (!valid_luid && (properties.deviceNodeMask || std::memcmp(properties.deviceLUID, zero, sizeof(zero)))) ||
            !scalar(view, row, "drm_queried", drm_queried) || !scalar(view, row, "pci_queried", pci_queried) ||
            (drm_queried != (identity && advertisements[id][13])) || (pci_queried != (identity && advertisements[id][14])) ||
            !scalar(view, row, "drm", nodes) || !scalar(view, row, "pci", bus) ||
            (!drm_queried && (nodes.hasPrimary || nodes.hasRender)) ||
            (!pci_queried && (bus.pciDomain || bus.pciBus || bus.pciDevice || bus.pciFunction)))
        {
            return false;
        }
        const VkPhysicalDeviceDrmPropertiesEXT drm{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT, nullptr,
            static_cast<VkBool32>(nodes.hasPrimary), static_cast<VkBool32>(nodes.hasRender), nodes.primaryMajor, nodes.primaryMinor, nodes.renderMajor, nodes.renderMinor };
        const VkPhysicalDevicePCIBusInfoPropertiesEXT pci{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT,
            nullptr, bus.pciDomain, bus.pciBus, bus.pciDevice, bus.pciFunction };
        SAuditAssociation& calculated = calculated_rows[i];
        calculated.device = id;
        if (!valid_addresses(drm, pci) ||
            (platform_available && !associate_device(view, adapters, i, properties, drm, (pci_queried != 0u), pci, calculated)))
        {
            return false;
        }
        if (complete)
        {
            const bool* const advertised = advertisements[id];
            std::uint8_t swapchain{}, khr_dependencies{}, ext_dependencies{}, hlsl{}, user_type{}, non_semantic{}, spirv{}, controls{};
            const bool surface = advertisements[0][4] && advertisements[0][5];
            if ((khr != static_cast<std::uint8_t>(advertised[2])) || (ext != static_cast<std::uint8_t>(advertised[3])) ||
                (driver != (baseline && ((api >= VK_API_VERSION_1_2) || advertised[0]))) ||
                !scalar(view, row, "swapchain", swapchain) || (swapchain != static_cast<std::uint8_t>(advertised[1])) ||
                !scalar(view, row, "khr_dependencies", khr_dependencies) ||
                (khr_dependencies != (baseline && swapchain && surface && advertisements[0][6])) ||
                !scalar(view, row, "ext_dependencies", ext_dependencies) ||
                (ext_dependencies != (baseline && swapchain && surface && advertisements[0][7])) ||
                !scalar(view, row, "google_hlsl", hlsl) || (hlsl != static_cast<std::uint8_t>(advertised[8])) ||
                !scalar(view, row, "google_user_type", user_type) || (user_type != static_cast<std::uint8_t>(advertised[9])) ||
                !scalar(view, row, "non_semantic", non_semantic) || (non_semantic != ((api >= VK_API_VERSION_1_3) || advertised[10])) ||
                !scalar(view, row, "spirv14", spirv) || (spirv != ((api >= VK_API_VERSION_1_2) || advertised[11])) ||
                !scalar(view, row, "float_controls", controls) || (controls != ((api >= VK_API_VERSION_1_2) || advertised[12])))
            {
                return false;
            }
        }
        extension_first += device.extension_count;
        for (unsigned kind = 3u; kind <= 15u; ++kind) expected[id][kind] = static_cast<std::uint8_t>(EQueryStatus::success);
        expected[id][5] = static_cast<std::uint8_t>(identity ? EQueryStatus::success : EQueryStatus::unsupported);
        expected[id][6] = static_cast<std::uint8_t>(driver ? EQueryStatus::success : EQueryStatus::unsupported);
        expected[id][7] = static_cast<std::uint8_t>(maintenance ? EQueryStatus::success : EQueryStatus::unsupported);
        expected[id][13] = expected[id][14] = expected[id][15] = static_cast<std::uint8_t>(EQueryStatus::not_requested);
        expected_paths[id][3] = expected_paths[id][4] = expected_paths[id][8] = expected_paths[id][9] =
            static_cast<unsigned>(baseline ? EQueryPath::core11 : EQueryPath::legacy);
        expected_paths[id][5] = static_cast<unsigned>(identity ? EQueryPath::core11 : EQueryPath::none);
        expected_paths[id][6] = static_cast<unsigned>(driver ? ((api >= VK_API_VERSION_1_2) ? EQueryPath::core12 : EQueryPath::khr) : EQueryPath::none);
        expected_paths[id][7] = static_cast<unsigned>(maintenance ? (khr ? EQueryPath::khr : EQueryPath::ext) : EQueryPath::none);
        expected_paths[id][10] = expected_paths[id][11] = static_cast<unsigned>(EQueryPath::legacy);
        expected_paths[id][12] = static_cast<unsigned>(EQueryPath::observation);
    }
    adapters.resolve(calculated_rows, devices.count, (complete != 0u));
    for (std::uint32_t i = 0u; i < devices.count; ++i)
    {
        const SAuditAssociation& calculated = calculated_rows[i];
        schema::CDataValueView association;
        rendering_audit_v1::VulkanAuditAssociation actual{};
        static_assert(sizeof(actual.luid) == sizeof(calculated.luid));
        if (!view.element(associations, i, association) || !association_reader.read(view, association, actual) ||
            (actual.device != calculated.device) || (actual.platform_adapter != calculated.adapter) ||
            (actual.match != static_cast<unsigned>(calculated.match)) || (actual.node_mask != calculated.node_mask) ||
            std::memcmp(actual.luid, calculated.luid, sizeof(actual.luid)))
        {
            return false;
        }
    }
    for (std::uint32_t i = 0u; i < layers.count; ++i)
    {
        schema::CDataValueView row;
        if (!view.element(layers, i, row) || !audit_text(view, row, "name", VK_MAX_EXTENSION_NAME_SIZE, true) ||
            !audit_text(view, row, "description", VK_MAX_DESCRIPTION_SIZE))
        {
            return false;
        }
    }
    for (std::uint32_t i = 0u; i < diagnostics.count; ++i)
    {
        schema::CDataValueView row;
        if (!view.element(diagnostics, i, row) || !audit_text(view, row, "name", sizeof(SDiagnostic::name)) ||
            !audit_text(view, row, "text", sizeof(SDiagnostic::text)))
        {
            return false;
        }
    }
    // Even a partial audit needs the successful query chain behind a claimed
    // identity. Other query families can fail independently.
    const auto query_required = [&](const std::uint32_t subject, const std::uint32_t kind) noexcept
    {
        if (complete) return expected[subject][kind] != 0u;
        return subject && (expected[subject][5] == static_cast<unsigned>(EQueryStatus::success)) &&
            ((kind == 3u) || (kind == 5u) || (kind == 10u));
    };
    std::uint8_t seen[maximum_devices + 1u][16]{};
    for (std::uint32_t i = 0u; i < queries.count; ++i)
    {
        schema::CDataValueView row;
        std::uint32_t subject{}, kind{}, status{}, path{}, limit{};
        std::uint64_t requested{}, allowed{};
        std::uint8_t has_result{};
        std::int32_t result{};
        if (!view.element(queries, i, row) || !audit_text(view, row, "diagnostic", 1024u) ||
            !scalar(view, row, "subject", subject) || (subject > devices.count) ||
            !scalar(view, row, "kind", kind) || !kind || (kind > 15u) || ((kind < 3u) != !subject) ||
            !scalar(view, row, "status", status) || !status || (status > 6u) ||
            !scalar(view, row, "path", path) || (path > 7u) || !scalar(view, row, "limit", limit) || (limit > 8u) ||
            !scalar(view, row, "requested", requested) || !scalar(view, row, "allowed", allowed) ||
            ((status == 6u) != (limit != 0u)) || (limit && (requested <= allowed)) ||
            !scalar(view, row, "has_vk_result", has_result) || !scalar(view, row, "vk_result", result) || (!has_result && result) ||
            ((kind == static_cast<unsigned>(EQueryKind::surface)) &&
                ((status != static_cast<unsigned>(EQueryStatus::not_requested)) || path || seen[subject][kind])) ||
            (has_result && (kind != 2u) && (kind != 10u)) ||
            (query_required(subject, kind) && (seen[subject][kind] || (status != expected[subject][kind]) || (path != expected_paths[subject][kind]) ||
                (has_result != ((kind == 2u) || (kind == 10u))) || result)))
        {
            return false;
        }
        seen[subject][kind] = 1u;
    }
    for (std::uint32_t subject = 0u; subject <= devices.count; ++subject)
    {
        for (unsigned kind = 1u; kind <= 15u; ++kind)
        {
            if (query_required(subject, kind) && !seen[subject][kind])
            {
                return false;
            }
        }
    }
    struct STable { const schema::SCollectionName& collection; std::uint32_t count; };
    const STable tables[]{
        { audit_collections::devices, devices.count },
        { audit_collections::properties, devices.count },
        { audit_collections::features, devices.count },
        { audit_collections::queues, totals.queues },
        { audit_collections::heaps, totals.heaps },
        { audit_collections::memory_types, totals.types },
        { audit_collections::formats, totals.formats },
        { audit_collections::layers, layers.count },
        { audit_collections::extensions, extensions.count },
        { audit_collections::queries, queries.count },
        { audit_collections::diagnostics, diagnostics.count },
        { audit_collections::associations, associations.count }
    };
    std::uint32_t found{};
    for (std::uint32_t i = 0u; i < view.entry_count(schema::EDataEntryKind::collection); ++i)
    {
        schema::SDataEntryInfo info;
        if (!view.entry(view.entry_at(schema::EDataEntryKind::collection, i), info))
        {
            return false;
        }
        if ((info.type_name.length() >= 8u) && (std::memcmp(info.type_name.cstring(), "Platform", 8u) == 0))
        {
            continue;
        }
        bool matched{};
        for (const STable& table : tables)
        {
            matched |= table.collection.matches(info) && !info.parent && table.count && (info.count == table.count);
        }
        if (!matched) return false;
        ++found;
    }
    std::uint32_t required{};
    for (const STable& table : tables) required += table.count ? 1u : 0u;
    return found == required;
}

static bool validate_audit_body(const schema::CDataBlockView& view, const SAuditProvenance& provenance,
    schema::detail::CDataOperation& operation, SAuditReaders& readers) noexcept
{
    CLiveDocument source;
    schema::CResolvedTypes canonical;
    schema::SDiagnostic diagnostic;
    if (!view.is_ready()) return false;
    if (!document_parser::parse(audit_schema_source(), source).accepted() || !canonical.resolve(source, diagnostic))
    {
        // The declarations are compiled-in input. Failure to prepare them is not
        // evidence that the caller's historical bytes are malformed.
        (void)operation.fail(schema::EDataOperationReason::allocation_failed);
        return false;
    }
    schema::CDeclarationCompatibility match{ canonical, *view.types(), schema::EDeclarationMatch::definition };
    for (std::uint32_t i = 0u; i < canonical.declaration_count(); ++i)
    {
        const schema::CTypesIndex type = canonical.declaration_at(i);
        if (!operation.work()) return false;
        const schema::ETypeMatchResult compared = match.compare_named(type, view, readers.associations);
        if (compared == schema::ETypeMatchResult::allocation_failed)
        {
            return operation.fail(schema::EDataOperationReason::allocation_failed);
        }
        if (compared != schema::ETypeMatchResult::match) return false;
    }
    const schema::CDataEntryHandle instance = view.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" });
    schema::CDataValueView header;
    std::uint32_t version{}, profile{}, clock{}, status{};
    std::uint64_t owner{}, capture{}, provider{}, platform_capture{}, revision{}, begin{}, end{};
    if (!view.value(instance, 0u, header) || !scalar(view, header, "version", version) || (version != 1u) ||
        !scalar(view, header, "profile", profile) || (profile != 1u) || !scalar(view, header, "clock", clock) || (clock != 1u) ||
        !scalar(view, header, "owner", owner) || (owner != provenance.owner) || !owner ||
        !scalar(view, header, "capture", capture) || (capture != provenance.capture) || !capture ||
        !scalar(view, header, "begin_ns", begin) || !scalar(view, header, "end_ns", end) || (end < begin) ||
        !scalar(view, header, "platform_status", status) || (status != static_cast<std::uint32_t>(provenance.platform_status)) ||
        !scalar(view, header, "platform_provider", provider) || (provider != provenance.platform.platform_instance.value) ||
        !scalar(view, header, "platform_capture", platform_capture) || (platform_capture != provenance.platform.capture_id) ||
        !scalar(view, header, "platform_revision", revision) || (revision != provenance.revision))
    {
        return false;
    }
    const char* const status_members[]{ "platform_service_status", "platform_last_update", "platform_failure_stage",
        "platform_failure_reason", "platform_error_domain", "platform_native_error" };
    const std::uint32_t status_values[]{ provenance.platform_service_status, static_cast<unsigned>(provenance.provider_status.last_update),
        static_cast<unsigned>(provenance.provider_status.failure.stage), static_cast<unsigned>(provenance.provider_status.failure.reason),
        static_cast<unsigned>(provenance.provider_status.failure.domain), provenance.provider_status.failure.native_error };
    for (unsigned i = 0u; i < std::extent_v<decltype(status_values)>; ++i)
    {
        std::uint32_t value{};
        if (!scalar(view, header, status_members[i], value) || (value != status_values[i]))
        {
            return false;
        }
    }
    std::uint8_t in_progress{};
    std::uint64_t completed_capture{};
    platform::reports::SProviderStatus checked_status;
    if (!scalar(view, header, "platform_in_progress", in_progress) || (in_progress != static_cast<std::uint8_t>(provenance.provider_status.in_progress)) ||
        !scalar(view, header, "platform_completed_capture", completed_capture) || (completed_capture != provenance.provider_status.completed_capture) ||
        !platform::reports::decode_status(platform::reports::encode_status(provenance.provider_status), checked_status))
    {
        return false;
    }
    const bool platform = provenance.platform_status == EQueryStatus::success;
    if (view.entry_count(schema::EDataEntryKind::instance) != (platform ? 2u : 1u))
    {
        return false;
    }
    if (platform)
    {
        CLiveDocument platform_source;
        schema::CResolvedTypes platform_types;
        if (!provider || !platform_capture || !revision || (completed_capture < platform_capture) ||
            ((checked_status.last_update == platform::reports::ELastUpdate::succeeded) && (completed_capture != platform_capture)))
        {
            return false;
        }
        if (!document_parser::parse(platform::reports::schema_source(), platform_source).accepted() ||
            !platform_types.resolve(platform_source, diagnostic))
        {
            return operation.fail(schema::EDataOperationReason::allocation_failed);
        }
        platform::reports::CReportValidation section;
        const schema::CDataEntryHandle report = view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" });
        platform::reports::SFailure failure = section.begin_section(view, report, provenance.platform, platform_types);
        bool complete{};
        while (!complete && (failure.reason == platform::reports::EReason::none)) failure = section.advance(complete);
        if (failure.reason != platform::reports::EReason::none)
        {
            if ((failure.reason == platform::reports::EReason::allocation_failed) ||
                (failure.reason == platform::reports::EReason::limit_exceeded))
            {
                (void)operation.fail((failure.reason == platform::reports::EReason::allocation_failed) ?
                    schema::EDataOperationReason::allocation_failed : schema::EDataOperationReason::limit_exceeded);
            }
            return false;
        }
        readers.modes = section.mode_reader();
        if (view.types()->declaration_count() != (canonical.declaration_count() + platform_types.declaration_count()))
        {
            return false;
        }
    }
    else if (view.types()->declaration_count() != canonical.declaration_count())
    {
        return false;
    }
    return audit_facts(view, header, readers.associations, provenance);
}

bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance,
    const schema::SDataOperationLimits limits, schema::SDataOperationDiagnostic& diagnostic, SAuditReaders& readers) noexcept
{
    schema::detail::CDataOperation operation{ limits, true };
    schema::detail::CDataOperationScope scope{ operation };
    operation.stage(schema::EDataOperationStage::validation);
    const CByteConstView bytes = view.file_bytes();
    SAuditReaders checked;
    const bool valid = operation.source(bytes.data(), bytes.size()) &&
        validate_audit_body(view, provenance, operation, checked) && schema::detail::data_healthy();
    if (valid) readers = checked;
    else
    {
        (void)operation.fail(schema::EDataOperationReason::invalid_input);
    }
    operation.diagnose(diagnostic);
    return valid;
}

bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance) noexcept
{
    schema::SDataOperationDiagnostic diagnostic;
    SAuditReaders readers;
    return validate_audit(view, provenance, {}, diagnostic, readers);
}

CDocumentWriteResult inspect_audit(const schema::CDataBlockView& view) noexcept
{
    CBakedDocumentBlock exported;
    schema::SDataOperationDiagnostic diagnostic;
    if (!schema::export_data(view, {}, exported, diagnostic))
    {
        MV_LOG(info, "Vulkan audit inspection failed reason {} limit {} requested {} allowed {}", static_cast<unsigned>(diagnostic.reason),
            static_cast<unsigned>(diagnostic.limit), diagnostic.requested, diagnostic.allowed);
        return {};
    }
    CDocumentWriteOptions options;
    options.mode = EDocumentWriteMode::strict_json;
    return document_writer::write(exported.document(), options);
}

}   //  namespace rendering::vulkan
