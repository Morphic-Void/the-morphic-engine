
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_report.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Named native-member mappings into owned logical documents; never native object bytes.

#include "runtime/vulkan_audit_report.hpp"
#include "runtime/vulkan_audit_layout.inl"
#include "runtime/vulkan_native_text.hpp"
#include "framework/platform/report.hpp"
#include "data_model/document_parser.hpp"
#include "schema/types/type_compatibility.hpp"
#include "schema/operations/data_operation_internal.hpp"
#include "debug/macros.hpp"
#include <algorithm>
#include <cmath>

namespace rendering::vulkan
{

static constexpr const char* k_status_names[]{ "", "success", "unsupported", "unavailable", "not_requested", "failed", "limited" };
static constexpr const char* k_kind_names[]{ "", "bootstrap", "devices", "properties", "features", "identity", "driver", "maintenance",
    "queues", "memory", "extensions", "formats", "shaders", "surface", "image", "budget" };
static constexpr const char* k_path_names[]{ "none", "legacy", "core11", "core12", "core13", "khr", "ext", "observation" };

CByteConstView audit_schema_source() noexcept
{
    static constexpr char source[] =
#include "runtime/vulkan_audit_types.inl"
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

static bool mode_members(CLiveDocument& document, const CNodeKey row, const schema::CResolvedTypes& canonical,
    const schema::CTypesIndex type, const unsigned depth, const bool move) noexcept
{
    schema::SType layout;
    if ((depth > 2u) || !canonical.type(type, layout))
    {
        return false;
    }
    const ELiveValueType kind = document.value_type(row);
    if ((layout.category != schema::ECategory::structure) && (layout.category != schema::ECategory::bit_structure))
    {
        if (layout.category == schema::ECategory::enumeration)
        {
            return (kind == ELiveValueType::string) || (kind == ELiveValueType::integer);
        }
        return (layout.category == schema::ECategory::primitive) &&
            ((layout.primitive == schema::EPrimitive::b8) ? (kind == ELiveValueType::boolean) : (kind == ELiveValueType::integer));
    }
    if ((kind != ELiveValueType::object) || (layout.count > 7u) || (document.child_count(row) != layout.count))
    {
        return false;
    }
    CNodeKey children[7];
    for (std::uint32_t ordinal = 0u; ordinal < layout.count; ++ordinal)
    {
        CPropertyNameId name;
        schema::CTypesIndex child_type;
        if (layout.category == schema::ECategory::structure)
        {
            schema::SMember member;
            if (!canonical.member(canonical.member_at(type, ordinal), member))
            {
                return false;
            }
            name = member.name;
            child_type = member.type;
        }
        else
        {
            schema::SField field;
            if (!canonical.field(canonical.field_at(type, ordinal), field))
            {
                return false;
            }
            name = field.name;
            child_type = field.type;
        }
        children[ordinal] = document.object_child(row, canonical.name(name));
        if (!children[ordinal] || !mode_members(document, children[ordinal], canonical, child_type, (depth + 1u), move))
        {
            return false;
        }
    }
    if (!move) return true;
    // Move payloads verbatim, including scalar presentation metadata. Keep the
    // collection row key/order and all surrounding declarations/references intact.
    const CNodeKey positional = document.create_array();
    if (!positional) return false;
    for (std::uint32_t ordinal = 0u; ordinal < layout.count; ++ordinal)
    {
        const CNodeKey payload = document.detach_payload(children[ordinal]);
        if (!payload || !document.append_child(positional, payload).succeeded())
        {
            return false;
        }
    }
    return document.erase_payload(row) && document.attach_payload(row, positional).is_valid();
}

bool prepare_platform_modes(CLiveDocument& document, const schema::CResolvedTypes& canonical) noexcept
{
    const CNodeKey data = document.object_child(document.root(), CStringView{ "data" });
    const CNodeKey group = document.object_child(data, CStringView{ "PlatformDisplayModeValue" });
    if (!group) return true;
    const CNodeKey collection = document.object_child(group, CStringView{ "mode_values" });
    const CNodeKey rows = document.object_child(collection, CStringView{ "data" });
    const schema::CTypesIndex type = canonical.find_type(CStringView{ "PlatformDisplayModeValue" });
    if ((document.child_count(group) != 1u) || (document.child_count(collection) != 1u) ||
        (document.value_type(rows) != ELiveValueType::array) ||
        (document.child_count(rows) > schema::SDataOperationLimits{}.records))
    {
        return false;
    }
    // Validate the entire correspondence before changing the first payload.
    for (const bool move : { false, true })
    {
        for (CNodeKey row = document.first_child(rows); row; row = document.next_sibling(row))
        {
            if (!mode_members(document, row, canonical, type, 0u, move))
            {
                return false;
            }
        }
    }
    return document.check_integrity();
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
#include "runtime/vulkan_audit_members.def"
#undef AUDIT_BEGIN
#undef AUDIT_END
#undef AUDIT_SCALAR
#undef AUDIT_U8
#undef AUDIT_U32
#undef AUDIT_U64
#undef AUDIT_SIZE
#undef AUDIT_I32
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
    void span(const char* const name, const std::uint32_t first, const std::uint32_t count) noexcept
    {
        const CNodeKey range = m_doc.create_object();
        if (!count) m_ok &= append(m_doc, range, m_doc.create_boolean(true, CStringView{ "empty" })).is_valid();
        else
        {
            m_ok &= append(m_doc, range, m_doc.create_string(CStringView{ name }, CStringView{ "collection" })).is_valid();
            m_ok &= append(m_doc, range, m_doc.create_signed_integer(first, CStringView{ "first" })).is_valid();
            m_ok &= append(m_doc, range, m_doc.create_unsigned_integer(count, CStringView{ "count" })).is_valid();
        }
        node(range);
    }
    bool valid() const noexcept { return m_ok; }
private:
    CLiveDocument& m_doc;
    const CNodeKey m_row;
    bool m_ok;
};

static CNodeKey collection(CLiveDocument& doc, const CNodeKey data, const char* const type, const char* const name) noexcept
{
    return append(doc, object(doc, object(doc, data, type), name), doc.create_array(CStringView{ "data" }));
}

bool author_audit(const SAuditFacts& facts, const SAuditProvenance& provenance, CLiveDocument& doc) noexcept
{
    if (!provenance.owner || !provenance.capture || !document_parser::parse(audit_schema_source(), doc).accepted())
    {
        return false;
    }
    const CNodeKey data = object(doc, doc.root(), "data");
    const CNodeKey devices = collection(doc, data, "VulkanAuditDevice", "vulkan_devices");
    const CNodeKey properties = collection(doc, data, "VulkanAuditPhysicalDeviceProperties", "vulkan_properties");
    const CNodeKey features = collection(doc, data, "VulkanAuditPhysicalDeviceFeatures", "vulkan_features");
    const CNodeKey heaps = collection(doc, data, "VulkanAuditMemoryHeap", "vulkan_heaps");
    const CNodeKey types = collection(doc, data, "VulkanAuditMemoryType", "vulkan_memory_types");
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
        row.span("vulkan_properties", (device.id - 1u), 1u);
        row.span("vulkan_features", (device.id - 1u), 1u);
        row.boolean(device.identity_queried); row.native(device.identity);
        row.boolean(device.driver_queried); row.native(device.driver);
        row.boolean(device.maintenance_queried); row.boolean(device.maintenance);
        row.boolean(device.khr_maintenance); row.boolean(device.ext_maintenance); row.boolean(device.swapchain);
        row.boolean(device.khr_dependencies); row.boolean(device.ext_dependencies);
        row.boolean(device.google_hlsl); row.boolean(device.google_user_type); row.boolean(device.non_semantic);
        row.boolean(device.spirv14); row.boolean(device.float_controls);
        row.span("vulkan_queues", device.queue_first, device.queue_count);
        row.span("vulkan_heaps", heap_first, device.memory.memoryHeapCount);
        row.span("vulkan_memory_types", type_first, device.memory.memoryTypeCount);
        row.span("vulkan_extensions", device.extension_first, device.extension_count);
        row.span("vulkan_formats", device.format_first, device.format_count);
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
    const CNodeKey queues = collection(doc, data, "VulkanAuditQueueFamilyProperties", "vulkan_queues");
    for (std::size_t n = 0u; n < facts.queues.size(); ++n)
    {
        const SAuditQueue& queue = facts.queues[n];
        if (!append(doc, queues, mapped(doc, queue.value)).is_valid())
        {
            return false;
        }
    }
    const CNodeKey formats = collection(doc, data, "VulkanAuditFormat", "vulkan_formats");
    for (std::size_t n = 0u; n < facts.formats.size(); ++n)
    {
        const SAuditFormat& format = facts.formats[n];
        CRow row{ doc, append(doc, formats, doc.create_array()) };
        row.add(format.format); row.native(format.value);
        if (!row.valid()) return false;
    }
    const CNodeKey extensions = collection(doc, data, "VulkanAuditExtension", "vulkan_extensions");
    for (std::size_t n = 0u; n < facts.extensions.size(); ++n)
    {
        const SAuditExtension& extension = facts.extensions[n];
        CRow row{ doc, append(doc, extensions, doc.create_array()) };
        row.add(extension.device); row.add(extension.source); row.text(extension.value.extensionName);
        row.add(extension.value.specVersion); row.boolean(extension.enabled);
        if (!row.valid()) return false;
    }
    const CNodeKey layers = collection(doc, data, "VulkanAuditLayer", "vulkan_layers");
    for (std::size_t n = 0u; n < facts.layers.size(); ++n)
    {
        const VkLayerProperties& layer = facts.layers[n];
        CRow row{ doc, append(doc, layers, doc.create_array()) };
        row.text(layer.layerName); row.text(layer.description); row.add(layer.specVersion); row.add(layer.implementationVersion);
        row.boolean((facts.config.diagnostics != EDiagnostics::off) && (std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0));
        if (!row.valid()) return false;
    }
    const CNodeKey queries = collection(doc, data, "VulkanAuditQuery", "vulkan_queries");
    for (std::size_t n = 0u; n < facts.queries.size(); ++n)
    {
        const SAuditQuery& query = facts.queries[n];
        CRow row{ doc, append(doc, queries, doc.create_array()) };
        row.add(query.subject); row.text(k_kind_names[static_cast<std::uint32_t>(query.kind)]); row.text(k_status_names[static_cast<std::uint32_t>(query.status)]);
        row.text(k_path_names[static_cast<std::uint32_t>(query.path)]); row.boolean(query.has_result); row.signed_value(query.result);
        row.add(static_cast<std::uint32_t>(query.limit)); row.add(query.requested); row.add(query.allowed); row.text(query.diagnostic);
        if (!row.valid()) return false;
    }
    const CNodeKey instance = object(doc, object(doc, object(doc, doc.root(), "instances"), "RenderingAuditHeader"), "rendering_audit");
    const CNodeKey associations = collection(doc, data, "VulkanAuditAssociation", "vulkan_associations");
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
    const CNodeKey diagnostics = collection(doc, data, "VulkanAuditDiagnostic", "vulkan_diagnostics");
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
    CRow header{ doc, append(doc, instance, doc.create_array(CStringView{ "declaration" })) };
    header.add(1u); header.text("vulkan_device_audit_v1"); header.add(provenance.owner); header.add(provenance.capture);
    header.add(facts.begin_ns); header.add(facts.end_ns); header.text("system_awake_ns"); header.boolean(facts.complete);
    header.text(k_status_names[static_cast<std::uint32_t>(provenance.platform_status)]); header.add(provenance.platform.platform_instance.value);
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
    header.span("vulkan_diagnostics", 0u, static_cast<std::uint32_t>(facts.diagnostics.records.size()));
    header.span("vulkan_devices", 0u, static_cast<std::uint32_t>(facts.devices.size()));
    header.span("vulkan_layers", 0u, static_cast<std::uint32_t>(facts.layers.size()));
    header.span("vulkan_extensions", 0u, static_cast<std::uint32_t>(facts.extensions.size()));
    header.span("vulkan_queries", 0u, static_cast<std::uint32_t>(facts.queries.size()));
    header.span("vulkan_associations", 0u, static_cast<std::uint32_t>(facts.devices.size()));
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
    const char* const type, const char* const name, schema::SDataRangeView& output) noexcept
{
    schema::CDataValueView value;
    if (!view.member(row, CStringView{ member }, value) || !view.span(value, output) || output.absent)
    {
        return false;
    }
    if (!output.count) return true;
    schema::SDataEntryInfo info;
    return view.entry(output.collection, info) && (info.type_name == CStringView{ type }) && (info.name == CStringView{ name });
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

bool associate_platform(SAuditFacts& facts, const schema::CDataBlockView& platform) noexcept
{
    if (facts.devices.size() > 64u) return false;
    facts.associations = {};
    const schema::CDataEntryHandle adapters = platform.find_collection(CStringView{ "PlatformAdapter" }, CStringView{ "adapters" });
    schema::SDataEntryInfo table;
    if (adapters && !platform.entry(adapters, table))
    {
        return false;
    }
    for (std::size_t n = 0u; n < facts.devices.size(); ++n)
    {
        const SAuditDevice& device = facts.devices[n];
        SAuditAssociation value;
        value.device = device.id;
        bool nonzero{};
        for (const std::uint8_t byte : device.identity.deviceLUID) nonzero |= byte != 0u;
        if (device.identity_queried && device.identity.deviceLUIDValid && nonzero)
        {
            std::memcpy(value.luid, device.identity.deviceLUID, sizeof(value.luid));
            value.node_mask = device.identity.deviceNodeMask;
            value.match = EAssociation::absent;
            std::uint32_t matches{};
            for (std::uint32_t a = 0u; a < table.count; ++a)
            {
                schema::CDataValueView adapter;
                schema::SDataRangeView identities;
                std::uint32_t id{};
                if (!platform.value(adapters, a, adapter) || !scalar(platform, adapter, "id", id) ||
                    !range(platform, adapter, "identities", "PlatformNativeIdentity", "native_identities", identities))
                {
                    return false;
                }
                bool matching{};
                for (std::uint32_t i = 0u; i < identities.count; ++i)
                {
                    schema::CDataValueView identity;
                    std::uint32_t kind{};
                    if (!platform.element(identities, i, identity) || !scalar(platform, identity, "kind", kind))
                    {
                        return false;
                    }
                    if (kind != static_cast<unsigned>(platform_report_v1::PlatformNativeIdentityKind::windows_adapter_luid))
                    {
                        continue;
                    }
                    schema::SDataRangeView bytes;
                    if (!range(platform, identity, "bytes", "PlatformByte", "identity_bytes", bytes) || (bytes.count != VK_LUID_SIZE))
                    {
                        return false;
                    }
                    bool same{ true };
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
                    matching |= same;
                }
                if (matching) { ++matches; value.adapter = id; }
            }
            if (matches == 1u) value.match = EAssociation::matched;
            if (matches > 1u) { value.match = EAssociation::ambiguous; value.adapter = 0u; }
        }
        if (!facts.associations.push_back(value))
        {
            return false;
        }
    }
    return true;
}

static bool audit_facts(const schema::CDataBlockView& view, const schema::CDataValueView& header) noexcept
{
    struct STable { const char* type; const char* name; std::uint32_t count{}; };
    STable tables[]{
        { "VulkanAuditDevice", "vulkan_devices" }, { "VulkanAuditPhysicalDeviceProperties", "vulkan_properties" },
        { "VulkanAuditPhysicalDeviceFeatures", "vulkan_features" }, { "VulkanAuditQueueFamilyProperties", "vulkan_queues" },
        { "VulkanAuditMemoryHeap", "vulkan_heaps" }, { "VulkanAuditMemoryType", "vulkan_memory_types" },
        { "VulkanAuditFormat", "vulkan_formats" }, { "VulkanAuditLayer", "vulkan_layers" },
        { "VulkanAuditExtension", "vulkan_extensions" }, { "VulkanAuditQuery", "vulkan_queries" },
        { "VulkanAuditDiagnostic", "vulkan_diagnostics" }, { "VulkanAuditAssociation", "vulkan_associations" }
    };
    schema::SDataRangeView devices, layers, extensions, queries, diagnostics, associations;
    if (!range(view, header, "devices", tables[0].type, tables[0].name, devices) || devices.first || (devices.count > 64u) ||
        !range(view, header, "layers", tables[7].type, tables[7].name, layers) || layers.first || (layers.count > 256u) ||
        !range(view, header, "extensions", tables[8].type, tables[8].name, extensions) || extensions.first || (extensions.count > 65536u) ||
        !range(view, header, "queries", tables[9].type, tables[9].name, queries) || queries.first || !queries.count || (queries.count > 1024u) ||
        !range(view, header, "diagnostics", tables[10].type, tables[10].name, diagnostics) || diagnostics.first || (diagnostics.count > 256u) ||
        !range(view, header, "associations", tables[11].type, tables[11].name, associations) || associations.first || (associations.count != devices.count))
    {
        return false;
    }
    tables[0].count = tables[1].count = tables[2].count = devices.count;
    tables[7].count = layers.count;
    tables[8].count = extensions.count;
    tables[9].count = queries.count;
    tables[10].count = diagnostics.count;
    tables[11].count = associations.count;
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
    static constexpr const char* extension_names[]{ VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME, VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME,
        VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME,
        VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME,
        VK_GOOGLE_HLSL_FUNCTIONALITY_1_EXTENSION_NAME, VK_GOOGLE_USER_TYPE_EXTENSION_NAME,
        VK_KHR_SHADER_NON_SEMANTIC_INFO_EXTENSION_NAME, VK_KHR_SPIRV_1_4_EXTENSION_NAME, VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME };
    bool advertisements[65][13]{}, enabled_names[13]{};
    struct SName { std::uint32_t owner, source; CStringView text; };
    TPodVector<SName> names;
    if (!names.reserve(extensions.count)) return false;
    std::uint32_t extension_counts[65]{}, instance_counts[2]{}, previous_owner{};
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
        if (!names.push_back({ owner, source, text.stored_text }))
        {
            return false;
        }
        for (unsigned n = 0u; n < 13u; ++n)
        {
            if (text.stored_text == CStringView{ extension_names[n] })
            {
                advertisements[owner][n] = true;
                if (!owner && enabled) enabled_names[n] = true;
            }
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
            if (a.source != b.source)
            {
                return a.source < b.source;
            }
            return std::strcmp(a.text.cstring(), b.text.cstring()) < 0;
        });
        for (std::size_t i = 1u; i < names.size(); ++i)
        {
            if ((names[i].owner == names[i - 1u].owner) && (names[i].source == names[i - 1u].source) &&
                (names[i].text == names[i - 1u].text))
            {
                return false;
            }
        }
    }
    if ((enabled_khr != static_cast<std::uint8_t>(enabled_names[6])) || (enabled_ext != static_cast<std::uint8_t>(enabled_names[7])) ||
        (instance_profile && (!enabled_names[4] || !enabled_names[5] || (!enabled_khr && !enabled_ext))))
    {
        return false;
    }
    std::uint32_t extension_first = extension_counts[0];
    SAuditFacts association_facts;
    if (!association_facts.devices.resize(devices.count))
    {
        return false;
    }
    std::uint8_t expected[65][16]{}, expected_paths[65][16]{};
    expected[0][1] = expected[0][2] = static_cast<std::uint8_t>(EQueryStatus::success);
    expected_paths[0][1] = static_cast<unsigned>(EQueryPath::observation);
    expected_paths[0][2] = static_cast<unsigned>(EQueryPath::legacy);
    for (std::uint32_t i = 0u; i < devices.count; ++i)
    {
        schema::CDataValueView row, properties;
        schema::SDataRangeView owned[7];
        const char* const members[]{ "properties", "features", "queues", "memory_heaps", "memory_types", "formats", "extensions" };
        const unsigned indices[]{ 1u, 2u, 3u, 4u, 5u, 6u, 8u };
        std::uint32_t id{}, api{}, physical_api{};
        std::uint8_t baseline{}, identity{}, driver{}, maintenance{}, support{}, khr{}, ext{};
        if (!view.element(devices, i, row) || !scalar(view, row, "id", id) || (id != (i + 1u)) ||
            !scalar(view, row, "effective_api", api) || !scalar(view, row, "baseline", baseline) || (baseline != (api >= VK_API_VERSION_1_1)) ||
            !scalar(view, row, "identity_queried", identity) || (complete && (identity != baseline)) ||
            !scalar(view, row, "driver_queried", driver) || (driver && !baseline) ||
            !scalar(view, row, "maintenance_queried", maintenance) || !scalar(view, row, "maintenance", support) || (support && !maintenance) ||
            !scalar(view, row, "khr_maintenance", khr) || !scalar(view, row, "ext_maintenance", ext) ||
            (complete && (maintenance != (baseline && (khr || ext)))))
        {
            return false;
        }
        for (unsigned r = 0u; r < 7u; ++r)
        {
            STable& table = tables[indices[r]];
            const std::uint32_t first = (r < 2u) ? i : ((r == 6u) ? extension_first : table.count);
            if (!range(view, row, members[r], table.type, table.name, owned[r]) || (owned[r].count && (owned[r].first != first)))
            {
                return false;
            }
            if ((r >= 2u) && (r < 6u)) table.count += owned[r].count;
        }
        if ((owned[0].count != 1u) || (owned[1].count != 1u) || (owned[2].count > limits.queues) ||
            (owned[3].count > VK_MAX_MEMORY_HEAPS) || (owned[4].count > VK_MAX_MEMORY_TYPES) ||
            (owned[5].count > 11u) || (complete && (owned[5].count != 11u)) ||
            (owned[6].count != extension_counts[id]) || (owned[6].count > limits.extensions) ||
            !view.element(owned[0], 0u, properties) || !scalar(view, properties, "apiVersion", physical_api) ||
            (api != std::min(instance_api, physical_api)))
        {
            return false;
        }
        schema::CDataValueView native_identity, native_driver;
        SAuditDevice& associated = association_facts.devices[i];
        associated = {};
        associated.id = id;
        associated.identity_queried = identity != 0u;
        if (!finite_limits(view, properties) || !audit_text(view, properties, "deviceName", VK_MAX_PHYSICAL_DEVICE_NAME_SIZE, true) ||
            !view.member(row, CStringView{ "identity" }, native_identity) ||
            !audit_bytes(view, native_identity, "deviceLUID", associated.identity.deviceLUID) ||
            !scalar(view, native_identity, "deviceNodeMask", associated.identity.deviceNodeMask) ||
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
        associated.identity.deviceLUIDValid = valid_luid;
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
        extension_first += owned[6].count;
        for (std::uint32_t n = 0u; n < owned[2].count; ++n)
        {
            schema::CDataValueView queue;
            std::uint32_t count{}, bits{};
            if (!view.element(owned[2], n, queue) || !scalar(view, queue, "queueCount", count) || !count ||
                !scalar(view, queue, "timestampValidBits", bits) || (bits > 64u))
            {
                return false;
            }
        }
        for (std::uint32_t n = 0u; n < owned[4].count; ++n)
        {
            schema::CDataValueView memory;
            std::uint32_t heap{};
            if (!view.element(owned[4], n, memory) || !scalar(view, memory, "heapIndex", heap) || (heap >= owned[3].count))
            {
                return false;
            }
        }
        for (std::uint32_t n = 0u; n < owned[5].count; ++n)
        {
            schema::CDataValueView format;
            std::uint32_t value{};
            if (!view.element(owned[5], n, format) || !scalar(view, format, "format", value) || (value != k_audit_formats[n]))
            {
                return false;
            }
        }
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
    std::uint32_t platform_status{};
    if (!scalar(view, header, "platform_status", platform_status))
    {
        return false;
    }
    if ((platform_status == static_cast<unsigned>(EQueryStatus::success)) && !associate_platform(association_facts, view))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < associations.count; ++i)
    {
        schema::CDataValueView row;
        SAuditAssociation actual, expected;
        expected.device = i + 1u;
        if (association_facts.associations.size()) expected = association_facts.associations[i];
        std::uint32_t match{};
        if (!view.element(associations, i, row) || !scalar(view, row, "device", actual.device) ||
            !scalar(view, row, "platform_adapter", actual.adapter) || !scalar(view, row, "match", match) ||
            !scalar(view, row, "node_mask", actual.node_mask) || !audit_bytes(view, row, "luid", actual.luid) ||
            (actual.device != expected.device) || (actual.adapter != expected.adapter) ||
            (match != static_cast<unsigned>(expected.match)) || (actual.node_mask != expected.node_mask) ||
            std::memcmp(actual.luid, expected.luid, sizeof(actual.luid)))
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
    std::uint8_t seen[65][16]{};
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
            (has_result && (kind != 2u) && (kind != 10u)) ||
            (complete && (seen[subject][kind] || (status != expected[subject][kind]) || (path != expected_paths[subject][kind]) ||
                (has_result != ((kind == 2u) || (kind == 10u))) || result)))
        {
            return false;
        }
        seen[subject][kind] = 1u;
    }
    if (complete)
    {
        for (std::uint32_t subject = 0u; subject <= devices.count; ++subject)
        {
            for (unsigned kind = 1u; kind <= 15u; ++kind)
            {
                if (expected[subject][kind] && !seen[subject][kind])
                {
                    return false;
                }
            }
        }
    }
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
            matched |= (info.type_name == CStringView{ table.type }) && (info.name == CStringView{ table.name }) &&
                !info.parent && table.count && (info.count == table.count);
        }
        if (!matched) return false;
        ++found;
    }
    std::uint32_t required{};
    for (const STable& table : tables) required += table.count ? 1u : 0u;
    return found == required;
}

static bool validate_audit_body(const schema::CDataBlockView& view, const SAuditProvenance& provenance,
    schema::detail::CDataOperation& operation) noexcept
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
        schema::SDeclaration declaration;
        if (!operation.work() || !canonical.declaration(type, declaration))
        {
            return false;
        }
        const schema::ETypeMatchResult compared = match.compare(type, view.types()->find_declaration(canonical.name(declaration.name)));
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
        if (!provider || !platform_capture || !revision)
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
        if (view.types()->declaration_count() != (canonical.declaration_count() + platform_types.declaration_count()))
        {
            return false;
        }
    }
    else if (view.types()->declaration_count() != canonical.declaration_count())
    {
        return false;
    }
    schema::SDataRangeView devices, queries;
    if (!range(view, header, "devices", "VulkanAuditDevice", "vulkan_devices", devices) || devices.first || (devices.count > 64u) ||
        !range(view, header, "queries", "VulkanAuditQuery", "vulkan_queries", queries) || queries.first || !queries.count)
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < devices.count; ++i)
    {
        schema::CDataValueView device;
        std::uint32_t id{};
        schema::SDataRangeView properties, features, queues, heaps, types, extensions, formats;
        if (!view.element(devices, i, device) || !scalar(view, device, "id", id) || (id != (i + 1u)) ||
            !range(view, device, "properties", "VulkanAuditPhysicalDeviceProperties", "vulkan_properties", properties) ||
            (properties.first != i) || (properties.count != 1u) ||
            !range(view, device, "features", "VulkanAuditPhysicalDeviceFeatures", "vulkan_features", features) ||
            (features.first != i) || (features.count != 1u) ||
            !range(view, device, "queues", "VulkanAuditQueueFamilyProperties", "vulkan_queues", queues) || (queues.count > 256u) ||
            !range(view, device, "memory_heaps", "VulkanAuditMemoryHeap", "vulkan_heaps", heaps) || (heaps.count > VK_MAX_MEMORY_HEAPS) ||
            !range(view, device, "memory_types", "VulkanAuditMemoryType", "vulkan_memory_types", types) || (types.count > VK_MAX_MEMORY_TYPES) ||
            !range(view, device, "extensions", "VulkanAuditExtension", "vulkan_extensions", extensions) || (extensions.count > 1024u) ||
            !range(view, device, "formats", "VulkanAuditFormat", "vulkan_formats", formats) || (formats.count > 11u))
        {
            return false;
        }
    }
    return audit_facts(view, header);
}

bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance,
    const schema::SDataOperationLimits limits, schema::SDataOperationDiagnostic& diagnostic) noexcept
{
    schema::detail::CDataOperation operation{ limits, true };
    schema::detail::CDataOperationScope scope{ operation };
    operation.stage(schema::EDataOperationStage::validation);
    const CByteConstView bytes = view.file_bytes();
    const bool valid = operation.source(bytes.data(), bytes.size()) &&
        validate_audit_body(view, provenance, operation) && schema::detail::data_healthy();
    if (!valid)
    {
        (void)operation.fail(schema::EDataOperationReason::invalid_input);
    }
    operation.diagnose(diagnostic);
    return valid;
}

bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance) noexcept
{
    schema::SDataOperationDiagnostic diagnostic;
    return validate_audit(view, provenance, {}, diagnostic);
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
