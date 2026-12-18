
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline_compare.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  Explicit audit facts, native correspondence and metered sorted typed multisets.

#include "runtime/vulkan/baseline/vulkan_baseline_compare.hpp"
#include "runtime/vulkan/audit/vulkan_audit_layout.inl"
#include "framework/platform/report.hpp"
#include "schema/operations/data_operation_internal.hpp"
#include <cmath>
#include <cstring>

namespace rendering::vulkan
{

//==============================================================================
//  Baseline field classification
//==============================================================================

enum class EFieldRole : std::uint8_t { value, observation, identity, collection };

struct SFieldRule { const char* type; const char* name; EFieldRole role; };
static constexpr SFieldRule k_fields[]{
    { "", "", EFieldRole::observation },
#define BASELINE_TYPE(Type)
#define BASELINE_FIELD(Type, Member, Role) { #Type, #Member, EFieldRole::Role },
#define BASELINE_END()
#include "runtime/vulkan/baseline/vulkan_baseline_fields.def"
#undef BASELINE_TYPE
#undef BASELINE_FIELD
#undef BASELINE_END
};
enum class EField : std::uint32_t
{
    none,
#define BASELINE_TYPE(Type)
#define BASELINE_FIELD(Type, Member, Role) Type##_##Member,
#define BASELINE_END()
#include "runtime/vulkan/baseline/vulkan_baseline_fields.def"
#undef BASELINE_TYPE
#undef BASELINE_FIELD
#undef BASELINE_END
};

const char* baseline_field_name(const std::uint32_t field) noexcept
{
    return (field < std::extent_v<decltype(k_fields)>) ? k_fields[field].name : "";
}

bool baseline_field_coverage(const schema::CResolvedTypes& types) noexcept
{
    std::size_t seen{};
    for (std::uint32_t i = 0u; i < types.declaration_count(); ++i)
    {
        if (!schema::detail::data_work()) return false;
        const schema::CTypesIndex type = types.declaration_at(i);
        schema::SDeclaration declaration;
        schema::SType shape;
        if (!types.declaration(type, declaration))
        {
            return false;
        }
        if (!types.type(type, shape) || ((shape.category != schema::ECategory::structure) &&
            (shape.category != schema::ECategory::bit_structure)))
        {
            continue;
        }
        const CStringView name = types.name(declaration.name);
        std::uint32_t first{ 1u };
        while ((first < std::extent_v<decltype(k_fields)>) && !(name == CStringView{ k_fields[first].type }))
        {
            if (!schema::detail::data_work()) return false;
            ++first;
        }
        if (first == std::extent_v<decltype(k_fields)>)
        {
            return false;
        }
        for (std::uint32_t member = 0u; member < shape.count; ++member)
        {
            if (!schema::detail::data_work()) return false;
            CPropertyNameId name_id;
            if (shape.category == schema::ECategory::structure)
            {
                schema::SMember definition;
                if (!types.member(types.member_at(type, member), definition))
                {
                    return false;
                }
                name_id = definition.name;
            }
            else
            {
                schema::SField definition;
                if (!types.field(types.field_at(type, member), definition))
                {
                    return false;
                }
                name_id = definition.name;
            }
            const std::uint32_t field = first + member;
            if ((field >= std::extent_v<decltype(k_fields)>) || !(name == CStringView{ k_fields[field].type }) ||
                !(types.name(name_id) == CStringView{ k_fields[field].name }))
            {
                return false;
            }
            ++seen;
        }
        if (((first + shape.count) < std::extent_v<decltype(k_fields)>) &&
            (name == CStringView{ k_fields[first + shape.count].type }))
        {
            return false;
        }
    }
    // A GPU-only partial report legitimately has no Platform declarations.
    std::size_t expected{};
    const bool platform = static_cast<bool>(types.find_type(CStringView{ "PlatformReportHeader" }));
    for (std::size_t i = 1u; i < std::extent_v<decltype(k_fields)>; ++i)
    {
        if (!schema::detail::data_work()) return false;
        if (platform || (std::strncmp(k_fields[i].type, "Platform", 8u) != 0)) ++expected;
    }
    return seen == expected;
}

//==============================================================================
//  Values and entity identities
//==============================================================================

struct SAtom
{
    EBaselineValue kind{};
    std::uint32_t field{}, component{};
    std::uint64_t number{};
    std::int64_t signed_number{};
    double real{};
    CStringView text;
};

struct SAtoms { std::uint32_t first{}, count{}; };

struct SEntity
{
    EBaselineSubject subject{};
    std::uint32_t id{}, ordinal{};
    std::uint32_t counterpart{ UINT32_MAX }, known_queries{};
    SAtoms key, device_key;
    SAtoms historical;
    bool valid{}, ambiguous{}, active_output{};
};

//==============================================================================
//  Comparison records and snapshot tables
//==============================================================================

enum class EGlobalScope : std::uint8_t
{
    none, layers, instance_extensions, validation_extensions, topology, monitors, active_modes, inactive_modes
};

struct SRecord
{
    EBaselineSubject subject{};
    EBaselineImpact impact{ EBaselineImpact::informational };
    EGlobalScope global_scope{};
    std::uint32_t id{}, entity{ UINT32_MAX }, group{};
    SAtoms key, values;
    bool known{ true }, coverage{}, unresolved{};
    bool masked{}, present{};
};

struct STable
{
    schema::CDataEntryHandle handle;
    std::uint32_t count{};
};

enum class ETable : std::uint8_t { devices, adapters, sources, displays, paths, catalogues, identities, queries, monitors, count };

struct SId { std::uint32_t id{}, ordinal{}; };

struct SSnapshot
{
    explicit SSnapshot(memory::CMemoryContext& memory) noexcept : atoms{ memory }, entities{ memory }, records{ memory },
        order{ memory }, scratch{ memory }, query_ids{ memory }, rules{ memory } {}
    const schema::CDataBlockView* view{};
    const SAuditReaders* readers{};
    rendering_audit_v1::RenderingAuditHeader audit{};
    platform_report_v1::PlatformReportHeader platform{};
    schema::CDataValueView header, platform_header;
    STable tables[static_cast<unsigned>(ETable::count)];
    TPodVector<SAtom> atoms;
    TPodVector<SEntity> entities;
    TPodVector<SRecord> records;
    TPodVector<std::uint32_t> order, scratch;
    TPodVector<SId> query_ids;
    TPodVector<std::uint32_t> rules;
    bool global_inventory[3]{};
    std::uint32_t missing[std::extent_v<decltype(k_fields)>]{};
    bool anonymous_displays{ true };
    bool active_modes{ true }, inactive_modes{ true };
    std::uint32_t unavailable_active{}, unavailable_inactive{};
    bool gpu_inventory{}, native_inventory{}, gpu_identity_complete{ true }, native_identity_complete{ true };
    std::uint32_t entity_first[6]{}, entity_count[6]{};
};

//==============================================================================
//  Comparison state and scratch storage
//==============================================================================

struct SCompareState
{
    explicit SCompareState(const schema::SDataOperationLimits limits, SBaselineComparison& result) noexcept
        : operation{ limits }, snapshots{ SSnapshot{ operation.memory_context() }, SSnapshot{ operation.memory_context() } }, result{ result } {}
    schema::detail::CDataOperation operation;
    SSnapshot snapshots[2];
    SBaselineComparison& result;
    enum class EPhase { setup, entities, correspondence, records, sort, compare, done };
    EPhase phase{};
    unsigned side{}, table{};
    std::uint32_t row{}, subrow{}, left{}, right{};
    std::uint32_t width{ 1u }, base{}, merge_left{}, merge_right{}, merge_end{}, merge_mid{}, merge_out{};
    bool merging{}, cancel{};
    std::uint64_t result_reservation{};
    std::uint64_t records_used{};
    // Current canonical mode masks contain six bits. Accumulate their typed
    // multiplicities while visiting modes, avoiding one sorted mask row per mode.
    std::uint32_t mode_masks[64]{};
    std::uint32_t preferred_cursor{};

    bool healthy() const noexcept
    {
        schema::SDataOperationDiagnostic error;
        operation.diagnose(error);
        return error.reason == schema::EDataOperationReason::none;
    }
    bool work(const std::uint64_t count = 1u) noexcept { return healthy() && operation.work(count); }
    bool count_records(const std::uint64_t count) noexcept
    {
        if (!healthy() || !operation.records(records_used + count))
        {
            return false;
        }
        records_used += count;
        return true;
    }
    bool fail(const schema::EDataOperationReason reason = schema::EDataOperationReason::invalid_input) noexcept
    {
        return operation.fail(reason);
    }
    bool atom(SSnapshot& snapshot, const SAtom value) noexcept
    {
        return work() && count_records(1u) &&
            (snapshot.atoms.push_back(value) || fail(schema::EDataOperationReason::allocation_failed));
    }
    bool number(SSnapshot& snapshot, const std::uint64_t value, const std::uint32_t field = 0u) noexcept
    {
        SAtom item;
        item.field = field;
        item.number = value;
        return atom(snapshot, item);
    }
    bool append(SSnapshot& snapshot, const SAtoms source) noexcept
    {
        for (std::uint32_t i = 0u; i < source.count; ++i)
        {
            const SAtom copy = snapshot.atoms[source.first + i];
            if (!atom(snapshot, copy)) return false;
        }
        return true;
    }
    bool scalar(const SSnapshot& snapshot, const schema::CDataValueView row, const char* const name, std::uint32_t& output) noexcept;
    bool fields(SSnapshot& snapshot, const schema::CDataValueView value, const std::uint32_t field = 0u,
        const std::uint32_t component = 0u, const unsigned depth = 0u) noexcept;
    int compare_atoms(const SSnapshot& a, const SAtoms x, const SSnapshot& b, const SAtoms y) noexcept;
    bool setup(SSnapshot& snapshot) noexcept;
    bool entity(SSnapshot& snapshot, const unsigned table, const std::uint32_t row) noexcept;
    bool observations(SSnapshot& snapshot, const EBaselineSubject subject, const schema::CDataValueView row) noexcept;
    bool monitor_record(SSnapshot& snapshot, const schema::CDataValueView row) noexcept;
    bool catalogue_inventory(SSnapshot& snapshot, const schema::CDataValueView row, const bool active) noexcept;
    bool records(SSnapshot& snapshot, const unsigned table, const std::uint32_t row) noexcept;
    bool record(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t entity, const std::uint32_t group,
        const schema::CDataValueView row, const EBaselineImpact impact, const bool known = true,
        const bool coverage = false, const bool unresolved = false, const SAtoms extra_key = {}, const bool multiset = false,
        const EGlobalScope global_scope = EGlobalScope::none, const unsigned observation = 0u) noexcept;
    bool masked_records(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t entity,
        const std::uint32_t group, const schema::CDataValueView row, const SBaselineFields coverage, const bool known) noexcept;
    bool key(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t id) noexcept;
    const SEntity* find(const SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t id) noexcept;
    bool query(const SSnapshot& snapshot, const std::uint32_t id, platform_report_v1::PlatformQueryResult& output) noexcept;
    bool query_key(SSnapshot& snapshot, const std::uint32_t id, bool& known, const unsigned depth = 0u) noexcept;
    bool query_reference(SSnapshot& snapshot, const std::uint32_t id, const std::uint32_t field) noexcept;
    bool known_scope(const SSnapshot& source, const SRecord& record, const SSnapshot& other) noexcept;
    bool native_key(SSnapshot& snapshot, const schema::CDataValueView row, SEntity& entity) noexcept;
    bool shared_native(const SSnapshot& a, const SEntity& left, const SSnapshot& b, const SEntity& right,
        bool& conflict, bool& comparable) noexcept;
    bool sort_step(SSnapshot& snapshot) noexcept;
    bool difference(const SRecord* const old, const SRecord* const fresh, const EBaselineChange change) noexcept;
    bool values(const SSnapshot& snapshot, const SAtoms atoms, std::uint32_t& first, std::uint32_t& count) noexcept;
    template<class T> bool reserve_result(TPodVector<T>& vector, const std::size_t size) noexcept
    {
        if (size <= vector.capacity()) return true;
        std::size_t capacity = vector.capacity() ? vector.capacity() : 16u;
        while (capacity < size)
        {
            if (!work() || (capacity > (SIZE_MAX >> 1u)))
            {
                return fail();
            }
            capacity <<= 1u;
        }
        const std::uint64_t bytes = (capacity * sizeof(T)) + 256u;
        const std::uint64_t previous = vector.capacity() ? ((vector.capacity() * sizeof(T)) + 256u) : 0u;
        if (!operation.output((result_reservation - previous) + bytes) || !operation.reserve_external(bytes))
        {
            return false;
        }
        // Result ownership must outlive this comparison's private allocator.
        schema::detail::CDataOperationScope publication{ operation.parent_context() };
        if (!vector.reallocate(vector.size(), capacity))
        {
            return fail(schema::EDataOperationReason::allocation_failed);
        }
        operation.release_external(previous);
        result_reservation += bytes - previous;
        return true;
    }
    void finish(const bool complete) noexcept;
};

template<class T>
static bool read_row(const schema::CDataBlockView& view, const schema::CDataValueView row, T& output) noexcept
{
    CByteConstView bytes;
    if (!view.bytes(row, bytes) || (bytes.size() != sizeof(T)))
    {
        return false;
    }
    std::memcpy(&output, bytes.data(), sizeof(T));
    return true;
}

static bool member_range(const schema::CDataBlockView& view, const schema::CDataValueView row,
    const char* const name, schema::SDataRangeView& output) noexcept
{
    schema::CDataValueView member;
    return view.member(row, CStringView{ name }, member) && view.span(member, output);
}

bool SCompareState::scalar(const SSnapshot& snapshot, const schema::CDataValueView row,
    const char* const name, std::uint32_t& output) noexcept
{
    schema::CDataValueView member;
    return work() && snapshot.view->member(row, CStringView{ name }, member) && read_row(*snapshot.view, member, output);
}

static std::uint32_t known_bit(const EField field) noexcept
{
    using F = EField;
    switch (field)
    {
        case F::PlatformDesktopState_rectangle: case F::PlatformSignalState_extent:
        case F::PlatformDesktopImageState_path_source_extent: case F::PlatformDisplayModeValue_extent: return 1u;
        case F::PlatformDesktopState_format: case F::PlatformSignalState_reported_refresh:
        case F::PlatformDesktopImageState_image_region: case F::PlatformDisplayModeValue_refresh: return 2u;
        case F::PlatformDesktopState_bits_per_pixel: case F::PlatformSignalState_physical_refresh:
        case F::PlatformDesktopImageState_image_clip: case F::PlatformDisplayModeValue_bits_per_pixel: return 4u;
        case F::PlatformDesktopState_refresh: case F::PlatformSignalState_virtual_refresh:
        case F::PlatformDisplayModeValue_scan: return 8u;
        case F::PlatformDesktopState_rotation: case F::PlatformSignalState_scan:
        case F::PlatformDisplayModeValue_scaling: return 16u;
        case F::PlatformDesktopState_scaling: case F::PlatformSignalState_rotation:
        case F::PlatformDisplayModeValue_rotation: return 32u;
        case F::PlatformSignalState_scaling: return 64u;
        default: return 0u;
    }
}

bool SCompareState::fields(SSnapshot& snapshot, const schema::CDataValueView value,
    const std::uint32_t field, const std::uint32_t component, const unsigned depth) noexcept
{
    if (!work() || !operation.depth(depth))
    {
        return false;
    }
    const schema::CDataBlockView& view = *snapshot.view;
    schema::SType type;
    if (!view.types()->type(value.type(), type))
    {
        return fail();
    }
    SAtom item;
    item.field = field;
    item.component = component;
    if (type.category == schema::ECategory::text)
    {
        schema::SDataTextView text;
        if (!view.text(value, text)) return fail();
        item.kind = text.absent ? EBaselineValue::absent : EBaselineValue::text;
        item.text = text.stored_text;
        return operation.bytes_work(item.text.length()) && atom(snapshot, item);
    }
    if (type.category == schema::ECategory::span)
    {
        return fail();
    }
    if (type.category == schema::ECategory::structure)
    {
        schema::SDeclaration declaration;
        if (!view.types()->declaration(value.type(), declaration))
        {
            return fail();
        }
        const CStringView name = view.types()->name(declaration.name);
        if (name == CStringView{ "PlatformRefresh" })
        {
            platform_report_v1::PlatformRefresh refresh{};
            if (!read_row(view, value, refresh))
            {
                return fail();
            }
            std::uint32_t numerator = refresh.numerator, denominator = refresh.denominator;
            if (refresh.precision == platform_report_v1::PlatformRefreshPrecision::rational)
            {
                std::uint32_t a = numerator, b = denominator;
                while (b)
                {
                    if (!work()) return false;
                    const std::uint32_t rest = a % b;
                    a = b;
                    b = rest;
                }
                if (!a) return fail();
                numerator /= a;
                denominator /= a;
            }
            item.kind = EBaselineValue::structure;
            item.number = static_cast<unsigned>(refresh.precision);
            return atom(snapshot, item) && number(snapshot, numerator, static_cast<unsigned>(EField::PlatformRefresh_numerator)) &&
                number(snapshot, denominator, static_cast<unsigned>(EField::PlatformRefresh_denominator));
        }
        if (value.type().query_value() >= snapshot.rules.size())
        {
            return fail();
        }
        const std::uint32_t first = snapshot.rules[value.type().query_value()];
        if (!first) return fail();
        std::uint32_t mask{};
        const bool masked = (name == CStringView{ "PlatformDesktopState" }) || (name == CStringView{ "PlatformSignalState" }) ||
            (name == CStringView{ "PlatformDesktopImageState" }) || (name == CStringView{ "PlatformDisplayModeValue" });
        if (masked && !scalar(snapshot, value, "known_fields", mask))
        {
            return fail();
        }
        item.kind = EBaselineValue::structure;
        if (!atom(snapshot, item)) return false;
        for (std::uint32_t i = 0u; i < type.count; ++i)
        {
            const std::uint32_t member = first + i;
            const SFieldRule& rule = k_fields[member];
            if (rule.role != EFieldRole::value) continue;
            const std::uint32_t bit = known_bit(static_cast<EField>(member));
            if (bit && !(mask & bit))
            {
                continue;
            }
            schema::CDataValueView child;
            if (!view.member(value, CStringView{ rule.name }, child) || !fields(snapshot, child, member, 0u, (depth + 1u)))
            {
                return false;
            }
        }
        return true;
    }
    if (type.category == schema::ECategory::array)
    {
        item.kind = EBaselineValue::array;
        item.number = type.count;
        if (!atom(snapshot, item)) return false;
        for (std::uint32_t i = 0u; i < type.count; ++i)
        {
            schema::CDataValueView child;
            if (!view.element(value, i, child) || !fields(snapshot, child, field, i, (depth + 1u)))
            {
                return false;
            }
        }
        return true;
    }
    CByteConstView bytes;
    if (!view.bytes(value, bytes) || (bytes.size() > sizeof(std::uint64_t)))
    {
        return fail();
    }
    if (type.category == schema::ECategory::enumeration)
    {
        if (!view.types()->type(type.element_or_storage, type))
        {
            return fail();
        }
    }
    if (type.primitive == schema::EPrimitive::f32)
    {
        float number{};
        if (!read_row(view, value, number) || !std::isfinite(number))
        {
            return fail();
        }
        item.kind = EBaselineValue::floating;
        item.real = number;
    }
    else if (type.primitive == schema::EPrimitive::i32)
    {
        std::int32_t number{};
        if (!read_row(view, value, number)) return fail();
        item.kind = EBaselineValue::signed_integer;
        item.signed_number = number;
    }
    else if ((type.primitive == schema::EPrimitive::u8) || (type.primitive == schema::EPrimitive::u32) ||
        (type.primitive == schema::EPrimitive::u64) || (type.primitive == schema::EPrimitive::b8) ||
        (type.category == schema::ECategory::bit_structure))
    {
        // Decode typed integer storage, not padding or a serialized row.
        for (std::size_t i = 0u; i < bytes.size(); ++i)
        {
            item.number |= static_cast<std::uint64_t>(bytes.data()[i]) << (i << 3u);
        }
    }
    else return fail();
    return atom(snapshot, item);
}

int SCompareState::compare_atoms(const SSnapshot& a, const SAtoms x, const SSnapshot& b, const SAtoms y) noexcept
{
    const std::uint32_t length = std::min(x.count, y.count);
    for (std::uint32_t i = 0u; i < length; ++i)
    {
        if (!work()) return 0;
        const SAtom& left = a.atoms[x.first + i];
        const SAtom& right = b.atoms[y.first + i];
        if (left.field != right.field)
        {
            return (left.field < right.field) ? -1 : 1;
        }
        if (left.component != right.component)
        {
            return (left.component < right.component) ? -1 : 1;
        }
        if (left.kind != right.kind)
        {
            return (left.kind < right.kind) ? -1 : 1;
        }
        switch (left.kind)
        {
            case EBaselineValue::text:
            {
                const std::size_t bytes = std::min(left.text.length(), right.text.length());
                if (!operation.bytes_work(bytes)) return 0;
                const int order = bytes ? std::memcmp(left.text.string(), right.text.string(), bytes) : 0;
                if (order) return order;
                if (left.text.length() != right.text.length())
                {
                    return (left.text.length() < right.text.length()) ? -1 : 1;
                }
                break;
            }
            case EBaselineValue::signed_integer:
            {
                if (left.signed_number != right.signed_number)
                {
                    return (left.signed_number < right.signed_number) ? -1 : 1;
                }
                break;
            }
            case EBaselineValue::floating:
            {
                if (left.real != right.real)
                {
                    return (left.real < right.real) ? -1 : 1;
                }
                break;
            }
            default:
            {
                if (left.number != right.number)
                {
                    return (left.number < right.number) ? -1 : 1;
                }
                break;
            }
        }
    }
    return (x.count == y.count) ? 0 : ((x.count < y.count) ? -1 : 1);
}

static EBaselineSubject table_subject(const unsigned table) noexcept
{
    return static_cast<EBaselineSubject>(static_cast<unsigned>(EBaselineSubject::device) + table);
}

const SEntity* SCompareState::find(const SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t id) noexcept
{
    for (std::size_t i = 0u; i < snapshot.entities.size(); ++i)
    {
        if (!work()) return nullptr;
        const SEntity& entity = snapshot.entities[i];
        if ((entity.subject == subject) && (entity.id == id))
        {
            return &entity;
        }
    }
    return nullptr;
}

bool SCompareState::key(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t id) noexcept
{
    if (!work()) return false;
    const SEntity* const entity = find(snapshot, subject, id);
    if (!entity || !entity->valid || entity->ambiguous)
    {
        return false;
    }
    const SAtoms copied = entity->key;
    return append(snapshot, copied);
}

bool SCompareState::setup(SSnapshot& snapshot) noexcept
{
    if (!snapshot.view) return true;
    const schema::CDataBlockView& view = *snapshot.view;
    if (!operation.source(view.file_bytes().data(), view.file_bytes().size()) || !baseline_field_coverage(*view.types()) ||
        !view.value(view.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" }), 0u, snapshot.header) ||
        !read_row(view, snapshot.header, snapshot.audit))
    {
        return fail();
    }
    snapshot.gpu_inventory = snapshot.audit.inventory_complete != 0;
    // Bootstrap success authenticates the copied lists. Each list also needs
    // evidence of its own enumeration; diagnostics-off skips the validation list.
    // Physical-device enumeration/correspondence is separate.
    schema::SDataRangeView bootstrap_queries;
    if (!member_range(view, snapshot.header, "queries", bootstrap_queries))
    {
        return fail();
    }
    unsigned bootstrap_count{};
    bool bootstrap_known{};
    for (std::uint32_t i = 0u; i < bootstrap_queries.count; ++i)
    {
        schema::CDataValueView row;
        rendering_audit_v1::VulkanAuditQuery query{};
        if (!work() || !view.element(bootstrap_queries, i, row) || !read_row(view, row, query))
        {
            return fail();
        }
        if (!query.subject && (query.kind == rendering_audit_v1::VulkanAuditQueryKind::bootstrap))
        {
            ++bootstrap_count;
            bootstrap_known = (query.status == rendering_audit_v1::VulkanAuditQueryStatus::success) &&
                (query.path == rendering_audit_v1::VulkanAuditQueryPath::observation) && !query.has_vk_result;
        }
    }
    const std::uint32_t attempts[]{ snapshot.audit.layer_attempts, snapshot.audit.global_attempts,
        snapshot.audit.validation_attempts };
    for (unsigned i = 0u; i < std::extent_v<decltype(attempts)>; ++i)
    {
        snapshot.global_inventory[i] = (bootstrap_count == 1u) && bootstrap_known && attempts[i] &&
            (attempts[i] <= snapshot.audit.bounds.attempts) && ((i != 2u) || snapshot.audit.validation_mode);
    }
    result.has_unresolved |= !snapshot.global_inventory[0] || !snapshot.global_inventory[1] ||
        (snapshot.audit.validation_mode && !snapshot.global_inventory[2]);
    for (std::uint32_t i = 1u; i < std::extent_v<decltype(k_fields)>; ++i)
    {
        if (!work()) return false;
        if ((i > 1u) && (std::strcmp(k_fields[i].type, k_fields[i - 1u].type) == 0))
        {
            continue;
        }
        const schema::CTypesIndex type = view.types()->find_type(CStringView{ k_fields[i].type });
        if (!type) continue;
        const std::size_t size = static_cast<std::size_t>(type.query_value()) + 1u;
        if (!operation.records(size) || !snapshot.rules.resize(std::max(snapshot.rules.size(), size)))
        {
            return fail(schema::EDataOperationReason::allocation_failed);
        }
        snapshot.rules[type.query_value()] = i;
    }
    struct SBinding { ETable table; const schema::SCollectionName& collection; };
    static constexpr SBinding bindings[]{
        { ETable::devices, audit_collections::devices },
        { ETable::adapters, platform::reports::collections::adapters },
        { ETable::sources, platform::reports::collections::sources },
        { ETable::displays, platform::reports::collections::displays },
        { ETable::paths, platform::reports::collections::paths },
        { ETable::catalogues, platform::reports::collections::catalogues },
        { ETable::identities, platform::reports::collections::identities },
        { ETable::queries, platform::reports::collections::queries },
        { ETable::monitors, platform::reports::collections::monitors }
    };
    static_assert(std::extent_v<decltype(bindings)> == static_cast<unsigned>(ETable::count));
    for (const SBinding& binding : bindings)
    {
        STable& table = snapshot.tables[static_cast<unsigned>(binding.table)];
        table.handle = binding.collection.find(view);
        schema::SDataEntryInfo info;
        if (table.handle && !view.entry(table.handle, info))
        {
            return fail();
        }
        table.count = info.count;
        if (!count_records(info.count)) return false;
    }
    if (snapshot.audit.platform_status == rendering_audit_v1::VulkanAuditQueryStatus::success)
    {
        if (!view.value(view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), 0u, snapshot.platform_header) ||
            !read_row(view, snapshot.platform_header, snapshot.platform))
        {
            return fail();
        }
    }
    else result.has_unresolved = true;
    const STable& queries = snapshot.tables[static_cast<unsigned>(ETable::queries)];
    if (snapshot.platform.discovery == platform_report_v1::PlatformDiscovery::captured)
    {
        // The predicate uses this active operation's sticky work/scratch budget.
        const SBaselineUsability usability = baseline_usability(view, false);
        snapshot.native_inventory = usability.topology_known;
        result.has_unresolved |= !usability.platform_complete;
    }
    for (std::uint32_t i = 0u; i < queries.count; ++i)
    {
        schema::CDataValueView row;
        std::uint32_t id{};
        if (!view.value(queries.handle, i, row) || !scalar(snapshot, row, "id", id) ||
            !snapshot.query_ids.push_back({ id, i }))
        {
            return fail(schema::EDataOperationReason::allocation_failed);
        }
    }
    return !snapshot.query_ids.size() || schema::detail::data_sort(snapshot.query_ids.data(),
        (snapshot.query_ids.data() + snapshot.query_ids.size()), [](const SId a, const SId b) noexcept { return a.id < b.id; });
}

bool SCompareState::query(const SSnapshot& snapshot, const std::uint32_t id, platform_report_v1::PlatformQueryResult& output) noexcept
{
    std::size_t first{}, end = snapshot.query_ids.size();
    while (first < end)
    {
        if (!work()) return false;
        const std::size_t middle = first + ((end - first) >> 1u);
        const SId value = snapshot.query_ids[middle];
        if (value.id == id)
        {
            schema::CDataValueView row;
            return snapshot.view->value(snapshot.tables[static_cast<unsigned>(ETable::queries)].handle, value.ordinal, row) &&
                read_row(*snapshot.view, row, output);
        }
        if (value.id < id) first = middle + 1u;
        else end = middle;
    }
    return false;
}

bool SCompareState::query_key(SSnapshot& snapshot, const std::uint32_t id, bool& known, const unsigned depth) noexcept
{
    using namespace platform_report_v1;
    if (!operation.depth(depth)) return false;
    PlatformQueryResult value{};
    if (!query(snapshot, id, value)) return fail();
    if (!number(snapshot, static_cast<unsigned>(value.kind)) || !number(snapshot, static_cast<unsigned>(value.api)) ||
        !number(snapshot, value.native_flags) || !number(snapshot, static_cast<unsigned>(value.subject_kind)))
    {
        return false;
    }
    if (value.subject_kind == PlatformSubjectKind::report)
    {
        return true;
    }
    if (value.subject_kind == PlatformSubjectKind::query)
    {
        return query_key(snapshot, value.subject_id, known, (depth + 1u));
    }
    if (value.subject_kind == PlatformSubjectKind::native_identity)
    {
        // Resolve the identity through its unique report-local owner. Scoped
        // LUID/CCD/GDI bytes remain inspection evidence, never a persistent key.
        const SEntity* owner{};
        PlatformNativeIdentity identity{};
        for (std::size_t i = 0u; i < snapshot.entities.size(); ++i)
        {
            const SEntity& entity = snapshot.entities[i];
            if ((entity.subject != EBaselineSubject::adapter) && (entity.subject != EBaselineSubject::source) &&
                (entity.subject != EBaselineSubject::display) && (entity.subject != EBaselineSubject::catalogue))
            {
                continue;
            }
            const unsigned table = static_cast<unsigned>(entity.subject) - static_cast<unsigned>(EBaselineSubject::device);
            schema::CDataValueView row;
            schema::SDataRangeView identities;
            if (!work() || !snapshot.view->value(snapshot.tables[table].handle, entity.ordinal, row) ||
                !member_range(*snapshot.view, row, "identities", identities))
            {
                return fail();
            }
            for (std::uint32_t j = 0u; j < identities.count; ++j)
            {
                schema::CDataValueView entry;
                PlatformNativeIdentity current{};
                if (!work() || !snapshot.view->element(identities, j, entry) || !read_row(*snapshot.view, entry, current))
                {
                    return fail();
                }
                if (current.id != value.subject_id)
                {
                    continue;
                }
                if (owner)
                {
                    known = false;
                    return true;
                }
                owner = &entity;
                identity = current;
            }
        }
        if (!owner || !owner->valid || owner->ambiguous)
        {
            known = false;
            return true;
        }
        return append(snapshot, owner->key) && number(snapshot, static_cast<unsigned>(identity.kind));
    }
    const EBaselineSubject subject = static_cast<EBaselineSubject>(static_cast<unsigned>(value.subject_kind));
    const SEntity* const owner = find(snapshot, subject, value.subject_id);
    if (!owner || !owner->valid || owner->ambiguous)
    {
        known = false;
        return healthy();
    }
    return append(snapshot, owner->key);
}

bool SCompareState::query_reference(SSnapshot& snapshot, const std::uint32_t id, const std::uint32_t field) noexcept
{
    SRecord& record = snapshot.records[snapshot.records.size() - 1u];
    bool known{ true };
    if (!number(snapshot, (id ? 1u : 0u), field) || (id && !query_key(snapshot, id, known)))
    {
        return false;
    }
    record.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - record.values.first;
    record.unresolved |= !known;
    result.has_unresolved |= !known;
    return true;
}

bool SCompareState::native_key(SSnapshot& snapshot, const schema::CDataValueView row, SEntity& entity) noexcept
{
    using namespace platform_report_v1;
    const schema::CDataBlockView& view = *snapshot.view;
    schema::SDataRangeView identities;
    if (!member_range(view, row, "identities", identities))
    {
        return fail();
    }
    // Keep every independent persistent text kind for conflict detection.
    // Capture, session and system evidence cannot establish continuity.
    entity.historical.first = static_cast<std::uint32_t>(snapshot.atoms.size());
    for (std::uint32_t i = 0u; i < identities.count; ++i)
    {
        schema::CDataValueView identity, text;
        PlatformNativeIdentity value{};
        if (!work() || !view.element(identities, i, identity) || !read_row(view, identity, value))
        {
            return fail();
        }
        if ((value.scope != PlatformIdentityScope::persistent) || !(value.permitted_uses & PlatformIdentityUses::historical))
        {
            continue;
        }
        schema::SDataTextView native;
        if (!view.member(identity, CStringView{ "text" }, text) || !view.text(text, native) ||
            native.absent || !native.stored_text.length() || !operation.bytes_work(native.stored_text.length()))
        {
            return fail();
        }
        SAtom item;
        item.field = static_cast<unsigned>(EField::PlatformNativeIdentity_kind);
        item.component = static_cast<unsigned>(value.kind);
        item.kind = EBaselineValue::text;
        item.text = native.stored_text;
        if (!atom(snapshot, item)) return false;
        ++entity.historical.count;
    }
    if (!entity.historical.count) return true;
    SAtom* const begin = snapshot.atoms.data() + entity.historical.first;
    if (!schema::detail::data_sort(begin, (begin + entity.historical.count),
        [](const SAtom& a, const SAtom& b) noexcept { return a.component < b.component; }))
    {
        return false;
    }
    for (std::uint32_t i = 1u; i < entity.historical.count; ++i)
    {
        if (!work()) return false;
        if ((begin[i].component == begin[i - 1u].component) && !(begin[i].text == begin[i - 1u].text))
        {
            entity.ambiguous = true;
            return true;
        }
    }
    // Use a deterministic representative. Retain the other kinds outside
    // the key for the independent correspondence pass.
    const SAtom representative = *begin;
    entity.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
    if (!number(snapshot, static_cast<unsigned>(entity.subject)) || !atom(snapshot, representative))
    {
        return false;
    }
    entity.valid = true;
    return true;
}

bool SCompareState::shared_native(const SSnapshot& a, const SEntity& left, const SSnapshot& b, const SEntity& right,
    bool& conflict, bool& comparable) noexcept
{
    bool shared{};
    std::uint32_t i{}, j{};
    while ((i < left.historical.count) && (j < right.historical.count))
    {
        if (!work()) return false;
        const SAtom& x = a.atoms[left.historical.first + i];
        const SAtom& y = b.atoms[right.historical.first + j];
        if (x.component == y.component)
        {
            if (!operation.bytes_work(std::min(x.text.length(), y.text.length())))
            {
                return false;
            }
            comparable = true;
            const bool same = x.text == y.text;
            shared |= same;
            conflict |= !same;
        }
        if (x.component <= y.component) ++i;
        if (y.component <= x.component) ++j;
    }
    return shared;
}

bool SCompareState::entity(SSnapshot& snapshot, const unsigned table_index, const std::uint32_t ordinal) noexcept
{
    using namespace platform_report_v1;
    const schema::CDataBlockView& view = *snapshot.view;
    const STable& table = snapshot.tables[table_index];
    schema::CDataValueView row;
    if (!view.value(table.handle, ordinal, row))
    {
        return fail();
    }
    SEntity entity;
    entity.subject = table_subject(table_index);
    entity.ordinal = ordinal;
    entity.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
    if (!scalar(snapshot, row, "id", entity.id) || !number(snapshot, static_cast<unsigned>(entity.subject)))
    {
        return fail();
    }
    if (table_index == static_cast<unsigned>(ETable::devices))
    {
        rendering_audit_v1::VulkanAuditDevice device{};
        if (!read_row(view, row, device)) return fail();
        bool nonzero{};
        for (const std::uint8_t byte : device.identity.deviceUUID) nonzero |= byte != 0u;
        entity.valid = device.identity_queried && nonzero;
        if (entity.valid)
        {
            for (const std::uint8_t byte : device.identity.deviceUUID)
            {
                if (!number(snapshot, byte)) return false;
            }
        }
    }
    else if ((table_index == static_cast<unsigned>(ETable::adapters)) || (table_index == static_cast<unsigned>(ETable::displays)))
    {
        const bool adapter = table_index == static_cast<unsigned>(ETable::adapters);
        if (!native_key(snapshot, row, entity))
        {
            return false;
        }
        if (adapter)
        {
            // A report-local association can contribute only its unique Vulkan
            // UUID. LUID, DRM and PCI addresses are system observations.
            schema::SDataRangeView associations;
            if (!member_range(view, snapshot.header, "associations", associations))
            {
                return fail();
            }
            const SEntity* selected{};
            for (std::uint32_t i = 0u; i < associations.count; ++i)
            {
                schema::CDataValueView row;
                rendering_audit_v1::VulkanAuditAssociation association{};
                if (!work() || !view.element(associations, i, row) || !snapshot.readers->associations.read(view, row, association))
                {
                    return fail();
                }
                if ((association.match != 2u) || (association.platform_adapter != entity.id))
                {
                    continue;
                }
                const SEntity* const device = find(snapshot, EBaselineSubject::device, association.device);
                if (selected || !device || !device->valid || device->ambiguous)
                {
                    selected = nullptr;
                    break;
                }
                selected = device;
            }
            if (selected && snapshot.gpu_inventory)
            {
                entity.device_key = selected->key;
                if (!entity.valid && !entity.ambiguous) entity.valid = append(snapshot, selected->key);
                if (!healthy()) return false;
            }
        }
        if (!adapter)
        {
            snapshot.anonymous_displays &= !entity.historical.count;
            PlatformDisplay display{};
            if (!read_row(view, row, display))
            {
                return fail();
            }
            entity.active_output = display.active == PlatformTruth::yes;
            entity.valid &= key(snapshot, EBaselineSubject::adapter, display.adapter_id);
        }
    }
    else if (table_index == static_cast<unsigned>(ETable::sources))
    {
        PlatformDisplaySource source{};
        if (!read_row(view, row, source)) return fail();
        entity.valid = key(snapshot, EBaselineSubject::adapter, source.adapter_id);
        // Sources are associated through their matched display endpoints. A
        // scoped source number or GDI label alone cannot identify a past source.
        const STable& paths = snapshot.tables[static_cast<unsigned>(ETable::paths)];
        TPodVector<std::uint32_t> endpoints;
        for (std::uint32_t i = 0u; i < paths.count; ++i)
        {
            schema::CDataValueView path;
            PlatformDisplayPath value{};
            if (!work() || !view.value(paths.handle, i, path) || !read_row(view, path, value))
            {
                return fail();
            }
            if (value.source_id != entity.id) continue;
            const SEntity* const display = find(snapshot, EBaselineSubject::display, value.display_id);
            if (!display || !display->valid || display->ambiguous)
            {
                entity.valid = false;
                continue;
            }
            if (!endpoints.push_back(static_cast<std::uint32_t>(display - snapshot.entities.data())))
            {
                return fail(schema::EDataOperationReason::allocation_failed);
            }
        }
        entity.valid &= endpoints.size() != 0u;
        if (endpoints.size() && !schema::detail::data_sort(endpoints.data(), (endpoints.data() + endpoints.size()),
            [&](const std::uint32_t a, const std::uint32_t b) noexcept
            { return compare_atoms(snapshot, snapshot.entities[a].key, snapshot, snapshot.entities[b].key) < 0; }))
        {
            return false;
        }
        for (std::size_t i = 0u; i < endpoints.size(); ++i)
        {
            if (!append(snapshot, snapshot.entities[endpoints[i]].key))
            {
                return false;
            }
        }
    }
    else if (table_index == static_cast<unsigned>(ETable::paths))
    {
        PlatformDisplayPath path{};
        if (!read_row(view, row, path)) return fail();
        entity.valid = key(snapshot, EBaselineSubject::source, path.source_id) && key(snapshot, EBaselineSubject::display, path.display_id);
    }
    else if (table_index == static_cast<unsigned>(ETable::catalogues))
    {
        PlatformModeCatalogue catalogue{};
        PlatformQueryResult provenance{};
        if (!read_row(view, row, catalogue) || !query(snapshot, catalogue.query_id, provenance))
        {
            return fail();
        }
        if (catalogue.scope == PlatformModeScope::display)
        {
            const SEntity* const output = find(snapshot, EBaselineSubject::display, catalogue.display_id);
            if (!output) return fail();
            entity.active_output = output->active_output;
            if (provenance.status != PlatformQueryStatus::success)
            {
                if (entity.active_output)
                {
                    ++snapshot.unavailable_active;
                    snapshot.active_modes = false;
                }
                else
                {
                    ++snapshot.unavailable_inactive;
                    snapshot.inactive_modes = false;
                }
            }
        }
        entity.known_queries = (provenance.status == PlatformQueryStatus::success) ? 1u : 0u;
        entity.valid = key(snapshot, EBaselineSubject::adapter, catalogue.adapter_id);
        if (catalogue.source_id) entity.valid &= key(snapshot, EBaselineSubject::source, catalogue.source_id);
        if (catalogue.display_id) entity.valid &= key(snapshot, EBaselineSubject::display, catalogue.display_id);
        if (!catalogue.source_id && !catalogue.display_id)
        {
            // Without a source or display link the catalogue has no
            // historically comparable endpoint in the admitted contract.
            entity.valid = false;
        }
        if (!number(snapshot, static_cast<unsigned>(catalogue.scope)) ||
            !number(snapshot, static_cast<unsigned>(provenance.kind)) || !number(snapshot, static_cast<unsigned>(provenance.api)) ||
            !number(snapshot, catalogue.filter_flags))
        {
            return false;
        }
        for (const char* const name : { "format_filter", "orientation_filter" })
        {
            schema::CDataValueView value;
            if (!view.member(row, CStringView{ name }, value) || !fields(snapshot, value))
            {
                return false;
            }
        }
    }
    entity.key.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - entity.key.first;
    if (entity.valid)
    {
        for (std::size_t i = 0u; i < snapshot.entities.size(); ++i)
        {
            SEntity& other = snapshot.entities[i];
            bool conflict{}, comparable{};
            if ((other.subject == entity.subject) && other.valid &&
                (!compare_atoms(snapshot, other.key, snapshot, entity.key) || shared_native(snapshot, other, snapshot, entity, conflict, comparable)))
            {
                entity.ambiguous = other.ambiguous = true;
            }
            if (!healthy()) return false;
        }
    }
    if (!entity.valid || entity.ambiguous)
    {
        result.has_unresolved = true;
        if (entity.subject == EBaselineSubject::device) snapshot.gpu_identity_complete = false;
        else snapshot.native_identity_complete = false;
    }
    if ((side == 1u) && entity.valid && !entity.ambiguous)
    {
        SSnapshot& previous = snapshots[0];
        for (std::size_t i = 0u; i < previous.entities.size(); ++i)
        {
            if (!work()) return false;
            SEntity& old = previous.entities[i];
            if ((old.subject == entity.subject) && old.valid && !old.ambiguous &&
                !compare_atoms(previous, old.key, snapshot, entity.key))
            {
                old.counterpart = static_cast<std::uint32_t>(snapshot.entities.size());
                entity.counterpart = static_cast<std::uint32_t>(i);
                break;
            }
        }
        if (!healthy()) return false;
    }
    return snapshot.entities.push_back(entity) || fail(schema::EDataOperationReason::allocation_failed);
}

bool SCompareState::known_scope(const SSnapshot& source, const SRecord& record, const SSnapshot& other) noexcept
{
    if (!work()) return false;
    if (record.global_scope >= EGlobalScope::topology)
    {
        if ((source.platform.query_profile != other.platform.query_profile) ||
            (other.platform.discovery != platform_report_v1::PlatformDiscovery::captured))
        {
            return false;
        }
        if (record.global_scope == EGlobalScope::monitors)
        {
            return other.platform.monitors.collection_id >= 0;
        }
        if (!other.anonymous_displays) return false;
        if (record.global_scope == EGlobalScope::active_modes)
        {
            return other.active_modes;
        }
        if (record.global_scope == EGlobalScope::inactive_modes)
        {
            return other.inactive_modes;
        }
        return !other.missing[record.group];
    }
    if (record.global_scope != EGlobalScope::none)
    {
        return other.global_inventory[static_cast<unsigned>(record.global_scope) - 1u];
    }
    if (record.entity == UINT32_MAX) return false;
    const SEntity& entity = source.entities[record.entity];
    if (!entity.valid || entity.ambiguous || (entity.counterpart == UINT32_MAX))
    {
        return false;
    }
    const SEntity& matched = other.entities[entity.counterpart];
    if (!matched.valid || matched.ambiguous)
    {
        return false;
    }
    if (entity.subject == EBaselineSubject::catalogue)
    {
        return matched.known_queries != 0u;
    }
    unsigned query{};
    switch (static_cast<EField>(record.group))
    {
        case EField::VulkanAuditDevice_queues: query = 8u; break;
        case EField::VulkanAuditDevice_memory_heaps: query = 9u; break;
        case EField::VulkanAuditDevice_extensions: query = 10u; break;
        case EField::VulkanAuditDevice_formats: query = 11u; break;
        default: return false;
    }
    return (entity.subject == EBaselineSubject::device) && ((matched.known_queries & (1u << query)) != 0u);
}

bool SCompareState::record(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t entity_index,
    const std::uint32_t group, const schema::CDataValueView row, const EBaselineImpact impact, const bool known,
    const bool coverage, const bool unresolved, const SAtoms extra_key, const bool multiset, const EGlobalScope global_scope,
    const unsigned observation) noexcept
{
    SRecord record;
    record.subject = subject;
    record.impact = impact;
    record.global_scope = global_scope;
    record.entity = entity_index;
    record.group = group;
    record.known = known;
    record.coverage = coverage;
    record.unresolved = unresolved || !known;
    record.masked = (observation & 1u) != 0u;
    record.present = (observation & 2u) != 0u;
    record.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
    if (entity_index != UINT32_MAX)
    {
        const SEntity entity = snapshot.entities[entity_index];
        record.id = entity.id;
        if (!entity.valid || entity.ambiguous)
        {
            result.has_unresolved = true;
            return true;
        }
        if (!append(snapshot, entity.key)) return false;
    }
    else if (!number(snapshot, static_cast<unsigned>(subject))) return false;
    if (!number(snapshot, group) || !append(snapshot, extra_key))
    {
        return false;
    }
    record.key.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - record.key.first;
    record.values.first = static_cast<std::uint32_t>(snapshot.atoms.size());
    if (record.masked && !record.present && known)
    {
        SAtom absent;
        absent.kind = EBaselineValue::absent;
        absent.field = group;
        if (!atom(snapshot, absent)) return false;
    }
    else if (known || coverage)
    {
        if (!fields(snapshot, row, group)) return false;
    }
    else
    {
        SAtom unknown;
        unknown.kind = EBaselineValue::unknown;
        unknown.field = group;
        if (!atom(snapshot, unknown)) return false;
    }
    record.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - record.values.first;
    if (multiset) record.key.count += record.values.count;
    return count_records(1u) && (snapshot.records.push_back(record) || fail(schema::EDataOperationReason::allocation_failed));
}

static std::uint32_t first_field(const CStringView type) noexcept
{
    for (std::uint32_t i = 1u; i < std::extent_v<decltype(k_fields)>; ++i)
    {
        if (!schema::detail::data_work()) return 0u;
        if (type == CStringView{ k_fields[i].type })
        {
            return i;
        }
    }
    return 0u;
}

bool SCompareState::masked_records(SSnapshot& snapshot, const EBaselineSubject subject, const std::uint32_t entity,
    const std::uint32_t group, const schema::CDataValueView row, const SBaselineFields coverage, const bool known) noexcept
{
    const schema::CDataBlockView& view = *snapshot.view;
    schema::SDeclaration declaration;
    schema::SType type;
    std::uint32_t supplied{};
    if (!view.types()->declaration(row.type(), declaration) || !view.types()->type(row.type(), type) ||
        !scalar(snapshot, row, "known_fields", supplied))
    {
        return fail();
    }
    const SAtoms parent{ static_cast<std::uint32_t>(snapshot.atoms.size()), 1u };
    if (!number(snapshot, group)) return false;
    const std::uint32_t first = first_field(view.types()->name(declaration.name));
    if (!first) return fail();
    result.has_unresolved |= !coverage.complete() || !known;
    for (std::uint32_t i = 0u; i < type.count; ++i)
    {
        const std::uint32_t field = first + i;
        if (k_fields[field].role != EFieldRole::value) continue;
        const std::uint32_t bit = known_bit(static_cast<EField>(field));
        const bool present = !bit || ((coverage.known & bit) != 0u);
        const bool required = (coverage.required & bit) != 0u;
        const bool unknown = bit && !present && (required || (supplied & bit));
        schema::CDataValueView value;
        if (!view.member(row, CStringView{ k_fields[field].name }, value) ||
            !record(snapshot, subject, entity, field, value, EBaselineImpact::surface_configuration,
                known, !bit, unknown, parent, false, EGlobalScope::none, (bit ? (present ? 3u : 1u) : 0u)))
        {
            return false;
        }
    }
    return true;
}

// No historical identity is available. Compare each independently supported
// observation as a multiset. A missing optional value blocks absence claims
// for that field only, leaving independent geometry and other facts intact.
bool SCompareState::observations(SSnapshot& snapshot, const EBaselineSubject subject, const schema::CDataValueView row) noexcept
{
    using namespace platform_report_v1;
    using F = EField;
    const schema::CDataBlockView& view = *snapshot.view;
    const auto observe = [&](const schema::CDataValueView parent, const F field, const bool known = true,
        const EBaselineImpact impact = EBaselineImpact::surface_configuration) noexcept
    {
        const unsigned index = static_cast<unsigned>(field);
        if (!known)
        {
            ++snapshot.missing[index];
            return true;
        }
        schema::CDataValueView value;
        return view.member(parent, CStringView{ k_fields[index].name }, value) &&
            record(snapshot, EBaselineSubject::report, UINT32_MAX, index, value, impact, true, false, false, {}, true, EGlobalScope::topology);
    };
    if (subject == EBaselineSubject::display)
    {
        PlatformDisplay display{};
        return read_row(view, row, display) &&
            observe(row, F::PlatformDisplay_active) &&
            observe(row, F::PlatformDisplay_available, (display.available != PlatformTruth::unknown)) &&
            observe(row, F::PlatformDisplay_primary, (display.primary != PlatformTruth::unknown)) &&
            observe(row, F::PlatformDisplay_non_desktop, (display.non_desktop != PlatformTruth::unknown)) &&
            observe(row, F::PlatformDisplay_connection, (display.connection.value != PlatformConnection::unknown)) &&
            observe(row, F::PlatformDisplay_label, (display.label.string_value_id >= 0), EBaselineImpact::informational) &&
            observe(row, F::PlatformDisplay_millimetres) && observe(row, F::PlatformDisplay_estimated_millidpi);
    }
    if (subject == EBaselineSubject::source)
    {
        PlatformDisplaySource source{};
        PlatformQueryResult transform{};
        schema::CDataValueView matrix;
        if (!read_row(view, row, source) || !observe(row, F::PlatformDisplaySource_desktop))
        {
            return false;
        }
        if (source.current_settings.query_id &&
            !observe(row, F::PlatformDisplaySource_current_settings, baseline_fields(source.current_settings).complete()))
        {
            return false;
        }
        if (!source.transform.query_id) return true;
        return query(snapshot, source.transform.query_id, transform) && view.member(row, CStringView{ "transform" }, matrix) &&
            observe(matrix, F::PlatformTransform_reflect_x) && observe(matrix, F::PlatformTransform_reflect_y) &&
            observe(row, F::PlatformDisplaySource_transform, (transform.status == PlatformQueryStatus::success));
    }
    PlatformDisplayPath path{};
    schema::CDataValueView signal;
    if (!read_row(view, row, path) || !view.member(row, CStringView{ "signal" }, signal))
    {
        return false;
    }
    const SBaselineFields coverage = baseline_fields(path.signal);
    for (const F field : { F::PlatformSignalState_extent, F::PlatformSignalState_scan, F::PlatformSignalState_rotation,
        F::PlatformSignalState_scaling, F::PlatformSignalState_physical_refresh, F::PlatformSignalState_reported_refresh,
        F::PlatformSignalState_virtual_refresh })
    {
        const unsigned bit = known_bit(field);
        if ((path.signal.applicable_fields & bit) && !observe(signal, field, ((coverage.known & bit) != 0u)))
        {
            return false;
        }
    }
    return observe(signal, F::PlatformSignalState_timing, true, EBaselineImpact::informational);
}

// Membership is an unordered set of local links. Without historical endpoint
// keys only its cardinality and active membership can be compared. Neither
// names nor optional property values identify a monitor or a member.
bool SCompareState::monitor_record(SSnapshot& snapshot, const schema::CDataValueView row) noexcept
{
    const schema::CDataBlockView& view = *snapshot.view;
    schema::SDataRangeView members;
    if (!member_range(view, row, "members", members))
    {
        return fail();
    }
    std::uint32_t active{};
    for (std::uint32_t i = 0u; i < members.count; ++i)
    {
        schema::CDataValueView link;
        std::uint32_t id{};
        if (!work() || !view.element(members, i, link) || !scalar(snapshot, link, "display_id", id))
        {
            return fail();
        }
        const SEntity* const member = find(snapshot, EBaselineSubject::display, id);
        if (!member) return fail();
        if (member->active_output) ++active;
    }
    if (!record(snapshot, EBaselineSubject::report, UINT32_MAX, static_cast<unsigned>(EField::PlatformReportHeader_monitors),
        row, EBaselineImpact::surface_configuration, true, false, false, {}, false, EGlobalScope::monitors))
    {
        return false;
    }
    SRecord& monitor = snapshot.records[snapshot.records.size() - 1u];
    if (!number(snapshot, members.count, static_cast<unsigned>(EField::PlatformLogicalMonitor_members)) ||
        !number(snapshot, active, static_cast<unsigned>(EField::PlatformDisplay_active)))
    {
        return false;
    }
    monitor.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - monitor.values.first;
    monitor.key.count += monitor.values.count;
    return true;
}

// Resolve active and preferred membership to values while visiting one
// compact mode per turn. Ordinals alone change when another mode is inserted.
bool SCompareState::catalogue_inventory(SSnapshot& snapshot, const schema::CDataValueView row, const bool active) noexcept
{
    using namespace platform_report_v1;
    const schema::CDataBlockView& view = *snapshot.view;
    PlatformModeCatalogue list{};
    schema::SDataRangeView modes, preferred;
    if (!read_row(view, row, list) || !member_range(view, row, "modes", modes) || !member_range(view, row, "preferred", preferred))
    {
        return fail();
    }
    if (modes.absent) return true;
    if (!subrow)
    {
        preferred_cursor = 0u;
        // One multiset entry per catalogue preserves grouping when two
        // displays exchange only part of their respective mode lists.
        SRecord list_record;
        list_record.subject = EBaselineSubject::report;
        list_record.group = static_cast<unsigned>(EField::PlatformModeCatalogue_modes);
        list_record.global_scope = active ? EGlobalScope::active_modes : EGlobalScope::inactive_modes;
        list_record.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
        if (!number(snapshot, static_cast<unsigned>(list_record.subject)) || !number(snapshot, list_record.group) ||
            !number(snapshot, active, static_cast<unsigned>(EField::PlatformDisplay_active)) || !count_records(1u) ||
            !snapshot.records.push_back(list_record))
        {
            return fail(schema::EDataOperationReason::allocation_failed);
        }
    }
    SRecord& item = snapshot.records[snapshot.records.size() - 1u];
    if (subrow == modes.count)
    {
        item.key.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - item.key.first;
        return true;
    }
    schema::CDataValueView mode;
    PlatformDisplayModeValue value{};
    if (!view.element(modes, subrow++, mode) || !snapshot.readers->modes.read(view, mode, value))
    {
        return fail();
    }
    bool selected{};
    if (preferred_cursor < preferred.count)
    {
        schema::CDataValueView entry;
        PlatformModeReference ref{};
        if (!view.element(preferred, preferred_cursor, entry) || !read_row(view, entry, ref))
        {
            return fail();
        }
        selected = ref.ordinal == subrow;
        if (selected) ++preferred_cursor;
    }
    const bool known = baseline_fields(value, list).complete();
    if (active) snapshot.active_modes &= known;
    else snapshot.inactive_modes &= known;
    item.unresolved |= !known;
    if (!fields(snapshot, mode, item.group) ||
        !number(snapshot, (list.active_ordinal == subrow), static_cast<unsigned>(EField::PlatformModeCatalogue_active_ordinal)) ||
        !number(snapshot, selected, static_cast<unsigned>(EField::PlatformModeCatalogue_preferred)))
    {
        return false;
    }
    return true;
}

bool SCompareState::records(SSnapshot& snapshot, const unsigned table_index, const std::uint32_t ordinal) noexcept
{
    using namespace platform_report_v1;
    const schema::CDataBlockView& view = *snapshot.view;
    const auto field_record = [&](const schema::CDataValueView row, const char* const name, const EField field,
        const EBaselineSubject subject, const std::uint32_t entity, const EBaselineImpact impact, const bool known = true) noexcept
    {
        schema::CDataValueView value;
        return view.member(row, CStringView{ name }, value) && record(snapshot, subject, entity, static_cast<unsigned>(field), value, impact, known);
    };
    // Header-level facts and explicitly scoped instance lists.
    if (table_index == 6u)
    {
        if (ordinal == 0u)
        {
            const std::uint32_t first = first_field(CStringView{ "RenderingAuditHeader" });
            for (std::uint32_t field = first; (field < std::extent_v<decltype(k_fields)>) &&
                (std::strcmp(k_fields[field].type, "RenderingAuditHeader") == 0); ++field)
            {
                if (k_fields[field].role != EFieldRole::value)
                {
                    continue;
                }
                const EField selected = static_cast<EField>(field);
                const bool platform = selected == EField::RenderingAuditHeader_platform_status;
                const bool inventory = selected == EField::RenderingAuditHeader_inventory_complete;
                schema::CDataValueView value;
                if (!view.member(snapshot.header, CStringView{ k_fields[field].name }, value) ||
                    !record(snapshot, (platform ? EBaselineSubject::report : EBaselineSubject::environment), UINT32_MAX, field,
                        value, ((platform || inventory) ? EBaselineImpact::new_use_not_authorised : EBaselineImpact::invalidate_prior_environment),
                        true, (platform || inventory), (platform ? !snapshot.platform_header : (inventory && !snapshot.gpu_inventory))))
                {
                    return false;
                }
            }
            if (snapshot.platform_header && !record(snapshot, EBaselineSubject::report, UINT32_MAX,
                static_cast<unsigned>(EField::PlatformReportHeader_kind), snapshot.platform_header,
                EBaselineImpact::surface_configuration, true, true, !snapshot.native_inventory))
            {
                return false;
            }
            if (snapshot.platform_header)
            {
                const unsigned group = static_cast<unsigned>(EField::PlatformReportHeader_mode_catalogues);
                if (!number(snapshot, snapshot.unavailable_active, group) || !number(snapshot, snapshot.unavailable_inactive, group))
                {
                    return false;
                }
                if (snapshot.anonymous_displays)
                {
                    if (!work(std::extent_v<decltype(k_fields)>))
                    {
                        return false;
                    }
                    for (unsigned field = 1u; field < std::extent_v<decltype(k_fields)>; ++field)
                    {
                        if (snapshot.missing[field] && !number(snapshot, snapshot.missing[field], field))
                        {
                            return false;
                        }
                    }
                }
                SRecord& coverage = snapshot.records[snapshot.records.size() - 1u];
                coverage.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - coverage.values.first;
            }
        }
        static constexpr const char* lists[]{ "layers", "extensions", "queries", "associations" };
        for (unsigned list = 0u; list < 4u; ++list)
        {
            schema::SDataRangeView rows;
            if (!member_range(view, snapshot.header, lists[list], rows))
            {
                return fail();
            }
            if (ordinal >= rows.count) continue;
            schema::CDataValueView row;
            if (!view.element(rows, ordinal, row))
            {
                return fail();
            }
            if (list == 0u)
            {
                schema::CDataValueView name;
                const std::uint32_t first = static_cast<std::uint32_t>(snapshot.atoms.size());
                if (!view.member(row, CStringView{ "name" }, name) || !fields(snapshot, name))
                {
                    return false;
                }
                const SAtoms key{ first, static_cast<std::uint32_t>(snapshot.atoms.size()) - first };
                const std::uint32_t rule = first_field(CStringView{ "VulkanAuditLayer" });
                for (std::uint32_t i = rule; (i < std::extent_v<decltype(k_fields)>) && (std::strcmp(k_fields[i].type, "VulkanAuditLayer") == 0); ++i)
                {
                    if (k_fields[i].role != EFieldRole::value)
                    {
                        continue;
                    }
                    schema::CDataValueView field;
                    if (!view.member(row, CStringView{ k_fields[i].name }, field) || !record(snapshot, EBaselineSubject::environment,
                        UINT32_MAX, i, field, ((static_cast<EField>(i) == EField::VulkanAuditLayer_description) ?
                            EBaselineImpact::informational : EBaselineImpact::invalidate_prior_environment), snapshot.global_inventory[0], false, false, key,
                            false, EGlobalScope::layers))
                    {
                        return false;
                    }
                }
            }
            else if (list == 1u)
            {
                rendering_audit_v1::VulkanAuditExtension extension{};
                if (!read_row(view, row, extension))
                {
                    return fail();
                }
                if (extension.device) continue;
                schema::CDataValueView name;
                const std::uint32_t first = static_cast<std::uint32_t>(snapshot.atoms.size());
                if (!number(snapshot, extension.source) || !view.member(row, CStringView{ "name" }, name) || !fields(snapshot, name))
                {
                    return false;
                }
                const SAtoms key{ first, static_cast<std::uint32_t>(snapshot.atoms.size()) - first };
                if (!record(snapshot, EBaselineSubject::environment, UINT32_MAX, static_cast<unsigned>(EField::RenderingAuditHeader_extensions),
                    row, EBaselineImpact::invalidate_prior_environment, snapshot.global_inventory[extension.source + 1u], false, false, key,
                        false, (extension.source ? EGlobalScope::validation_extensions : EGlobalScope::instance_extensions)))
                {
                    return false;
                }
            }
            else if (list == 2u)
            {
                rendering_audit_v1::VulkanAuditQuery query{};
                if (!read_row(view, row, query))
                {
                    return fail();
                }
                std::uint32_t entity{ UINT32_MAX };
                if (query.subject)
                {
                    const SEntity* const owner = find(snapshot, EBaselineSubject::device, query.subject);
                    if (!owner) return fail();
                    entity = static_cast<std::uint32_t>(owner - snapshot.entities.data());
                }
                const std::uint32_t first = static_cast<std::uint32_t>(snapshot.atoms.size());
                if (!number(snapshot, static_cast<unsigned>(query.kind)))
                {
                    return false;
                }
                const bool unknown = (query.status == rendering_audit_v1::VulkanAuditQueryStatus::failed) ||
                    (query.status == rendering_audit_v1::VulkanAuditQueryStatus::limited) ||
                    (query.status == rendering_audit_v1::VulkanAuditQueryStatus::unavailable);
                if (!record(snapshot, (query.subject ? EBaselineSubject::device : EBaselineSubject::environment), entity,
                    static_cast<unsigned>(EField::RenderingAuditHeader_queries), row, EBaselineImpact::new_use_not_authorised,
                    true, true, unknown, { first, 1u }))
                {
                    return false;
                }
            }
            else
            {
                rendering_audit_v1::VulkanAuditAssociation association{};
                if (!snapshot.readers->associations.read(view, row, association))
                {
                    return fail();
                }
                const SEntity* const device = find(snapshot, EBaselineSubject::device, association.device);
                if (!device) return fail();
                if (!device->valid || device->ambiguous)
                {
                    continue;
                }
                const std::uint32_t entity = static_cast<std::uint32_t>(device - snapshot.entities.data());
                const bool unknown = (association.match == 1u) || (association.match == 4u);
                if (!record(snapshot, EBaselineSubject::device, entity, static_cast<unsigned>(EField::RenderingAuditHeader_associations),
                    row, EBaselineImpact::surface_configuration, true, true, unknown))
                {
                    return false;
                }
                if (association.match == 2u)
                {
                    SRecord& record = snapshot.records[snapshot.records.size() - 1u];
                    if (!key(snapshot, EBaselineSubject::adapter, association.platform_adapter))
                    {
                        if (!healthy()) return false;
                        record.unresolved = result.has_unresolved = true;
                        record.known = record.coverage = false;
                    }
                    record.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - record.values.first;
                }
            }
        }
        return true;
    }
    if (table_index == 7u)
    {
        const STable& queries = snapshot.tables[static_cast<unsigned>(ETable::queries)];
        schema::CDataValueView row;
        PlatformQueryResult query{};
        if (!view.value(queries.handle, ordinal, row) || !read_row(view, row, query))
        {
            return fail();
        }
        const std::uint32_t first = static_cast<std::uint32_t>(snapshot.atoms.size());
        bool known{ true };
        if (!query_key(snapshot, query.id, known))
        {
            return false;
        }
        const SAtoms key{ first, static_cast<std::uint32_t>(snapshot.atoms.size()) - first };
        const bool unknown = (query.status == PlatformQueryStatus::failed) || (query.status == PlatformQueryStatus::unavailable) ||
            (query.status == PlatformQueryStatus::blocked) || !known;
        if (!record(snapshot, EBaselineSubject::query, UINT32_MAX, static_cast<unsigned>(EField::PlatformReportHeader_queries), row,
            EBaselineImpact::new_use_not_authorised, known, known, unknown, key))
        {
            return false;
        }
        snapshot.records[snapshot.records.size() - 1u].id = query.id;
        return query_reference(snapshot, query.blocked_by_query_id, static_cast<unsigned>(EField::PlatformQueryResult_blocked_by_query_id));
    }
    const STable& table = snapshot.tables[table_index];
    schema::CDataValueView row;
    if (!view.value(table.handle, ordinal, row))
    {
        return fail();
    }
    if (table_index == static_cast<unsigned>(ETable::monitors))
    {
        return monitor_record(snapshot, row);
    }
    const EBaselineSubject subject = table_subject(table_index);
    std::uint32_t id{};
    if (!scalar(snapshot, row, "id", id)) return fail();
    const std::uint32_t entity = snapshot.entity_first[table_index] + ordinal;
    if (entity >= snapshot.entities.size()) return fail();
    const SEntity* const entity_pointer = &snapshot.entities[entity];
    if ((entity_pointer->subject != subject) || (entity_pointer->id != id))
    {
        return fail();
    }
    if (!entity_pointer->valid || entity_pointer->ambiguous)
    {
        result.has_unresolved = true;
        // When no display carries historical evidence, compare observations
        // as unordered report inventories. No member gains a counterpart.
        if (snapshot.anonymous_displays && (subject == EBaselineSubject::catalogue))
        {
            PlatformModeCatalogue list{};
            if (!read_row(view, row, list)) return fail();
            if (list.scope == PlatformModeScope::display)
            {
                return catalogue_inventory(snapshot, row, entity_pointer->active_output);
            }
        }
        if (snapshot.anonymous_displays && ((subject == EBaselineSubject::source) ||
            (subject == EBaselineSubject::display) || (subject == EBaselineSubject::path)))
        {
            return observations(snapshot, subject, row);
        }
        SRecord unknown;
        unknown.subject = subject;
        unknown.id = id;
        unknown.entity = entity;
        unknown.impact = (subject == EBaselineSubject::device) ? EBaselineImpact::invalidate_prior_environment :
            EBaselineImpact::surface_configuration;
        unknown.known = false;
        unknown.unresolved = true;
        unknown.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
        if (!number(snapshot, static_cast<unsigned>(subject)))
        {
            return false;
        }
        SAtom value;
        value.kind = EBaselineValue::unknown;
        if (!atom(snapshot, value)) return false;
        unknown.key.count = 2u;
        unknown.values = { unknown.key.first + 1u, 1u };
        return count_records(1u) && snapshot.records.push_back(unknown);
    }
    if (table_index == 0u)
    {
        rendering_audit_v1::VulkanAuditDevice device{};
        if (!read_row(view, row, device)) return fail();
        // Use the query outcome for each independent fact family, including in a
        // partial live report. Unrelated failures never hide a known driver change.
        bool known[16]{};
        schema::SDataRangeView queries;
        if (!member_range(view, snapshot.header, "queries", queries))
        {
            return fail();
        }
        for (std::uint32_t i = 0u; i < queries.count; ++i)
        {
            schema::CDataValueView q;
            rendering_audit_v1::VulkanAuditQuery value{};
            if (!work() || !view.element(queries, i, q) || !read_row(view, q, value))
            {
                return fail();
            }
            if (value.subject == id)
            {
                const unsigned kind = static_cast<unsigned>(value.kind);
                known[kind] = value.status == rendering_audit_v1::VulkanAuditQueryStatus::success;
                if (known[kind]) snapshot.entities[entity].known_queries |= 1u << kind;
            }
        }
        const std::uint32_t first = first_field(CStringView{ "VulkanAuditDevice" });
        for (std::uint32_t i = first; (i < std::extent_v<decltype(k_fields)>) && (std::strcmp(k_fields[i].type, "VulkanAuditDevice") == 0); ++i)
        {
            if (k_fields[i].role != EFieldRole::value)
            {
                continue;
            }
            bool available{ true };
            if (static_cast<EField>(i) == EField::VulkanAuditDevice_identity) available = known[5];
            if (static_cast<EField>(i) == EField::VulkanAuditDevice_driver) available = known[6];
            if (!available) continue; // Guarded unsupported queries carry no claimed value.
            if (!field_record(row, k_fields[i].name, static_cast<EField>(i), subject, entity,
                EBaselineImpact::invalidate_prior_environment))
            {
                return false;
            }
        }
        static constexpr const char* groups[]{ "properties", "features", "queues", "memory_heaps", "extensions", "formats" };
        static constexpr unsigned query_kinds[]{ 3u, 4u, 8u, 9u, 10u, 11u };
        static constexpr EField group_fields[]{ EField::VulkanAuditDevice_properties, EField::VulkanAuditDevice_features,
            EField::VulkanAuditDevice_queues, EField::VulkanAuditDevice_memory_heaps, EField::VulkanAuditDevice_extensions,
            EField::VulkanAuditDevice_formats };
        for (unsigned group = 0u; group < 6u; ++group)
        {
            schema::SDataRangeView values;
            if (!member_range(view, row, groups[group], values))
            {
                return fail();
            }
            if (!known[query_kinds[group]])
            {
                result.has_unresolved = true;
                continue;
            }
            for (std::uint32_t i = 0u; i < values.count; ++i)
            {
                schema::CDataValueView value;
                if (!work() || !view.element(values, i, value))
                {
                    return fail();
                }
                if (group == 0u)
                {
                    const std::uint32_t property = first_field(CStringView{ "VulkanAuditPhysicalDeviceProperties" });
                    for (std::uint32_t p = property; (p < std::extent_v<decltype(k_fields)>) &&
                        (std::strcmp(k_fields[p].type, "VulkanAuditPhysicalDeviceProperties") == 0); ++p)
                    {
                        if (!field_record(value, k_fields[p].name, static_cast<EField>(p), subject, entity,
                            ((static_cast<EField>(p) == EField::VulkanAuditPhysicalDeviceProperties_deviceName) ?
                                EBaselineImpact::informational : EBaselineImpact::invalidate_prior_environment)))
                        {
                            return false;
                        }
                    }
                    continue;
                }
                SAtoms extra;
                if (group == 3u)
                {
                    // A heap and its incident memory types form one typed multiset
                    // member. Identical heaps stay distinct through multiplicity.
                    schema::SDataRangeView memory;
                    if (!member_range(view, row, "memory_types", memory) || (memory.count > VK_MAX_MEMORY_TYPES))
                    {
                        return fail();
                    }
                    std::uint32_t flags[VK_MAX_MEMORY_TYPES];
                    std::uint32_t count{};
                    for (std::uint32_t t = 0u; t < memory.count; ++t)
                    {
                        schema::CDataValueView type;
                        rendering_audit_v1::VulkanAuditMemoryType native{};
                        if (!work() || !view.element(memory, t, type) || !read_row(view, type, native))
                        {
                            return fail();
                        }
                        if (native.heapIndex == i) flags[count++] = native.propertyFlags;
                    }
                    if (count && !schema::detail::data_sort(flags, (flags + count),
                        [](const std::uint32_t a, const std::uint32_t b) noexcept { return a < b; }))
                    {
                        return false;
                    }
                    extra.first = static_cast<std::uint32_t>(snapshot.atoms.size());
                    if (!number(snapshot, count))
                    {
                        return false;
                    }
                    for (std::uint32_t t = 0u; t < count; ++t)
                    {
                        if (!number(snapshot, flags[t], static_cast<unsigned>(EField::VulkanAuditMemoryType_propertyFlags)))
                        {
                            return false;
                        }
                    }
                    extra.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - extra.first;
                }
                else if (group == 4u)
                {
                    schema::CDataValueView name;
                    extra.first = static_cast<std::uint32_t>(snapshot.atoms.size());
                    if (!view.member(value, CStringView{ "name" }, name) || !fields(snapshot, name))
                    {
                        return false;
                    }
                    extra.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - extra.first;
                }
                else if (group == 5u)
                {
                    std::uint32_t format{};
                    extra.first = static_cast<std::uint32_t>(snapshot.atoms.size());
                    if (!scalar(snapshot, value, "format", format) || !number(snapshot, format))
                    {
                        return false;
                    }
                    extra.count = 1u;
                }
                if (!record(snapshot, subject, entity, static_cast<unsigned>(group_fields[group]), value,
                    ((group == 5u) ? EBaselineImpact::attachment_format : EBaselineImpact::invalidate_prior_environment),
                    true, false, false, extra, ((group == 2u) || (group == 3u))))
                {
                    return false;
                }
            }
        }
        return true;
    }
    if (table_index == static_cast<unsigned>(ETable::catalogues))
    {
        PlatformModeCatalogue catalogue{};
        PlatformQueryResult provenance{};
        schema::SDataRangeView modes;
        if (!read_row(view, row, catalogue) || !query(snapshot, catalogue.query_id, provenance) ||
            !member_range(view, row, "modes", modes))
        {
            return fail();
        }
        if (!subrow)
        {
            if (!work(std::extent_v<decltype(mode_masks)>)) return false;
            std::memset(mode_masks, 0, sizeof(mode_masks));
            if (!record(snapshot, subject, entity, static_cast<unsigned>(EField::PlatformModeCatalogue_id), row,
                EBaselineImpact::informational, (provenance.status == PlatformQueryStatus::success)))
            {
                return false;
            }
        }
        if (provenance.status != PlatformQueryStatus::success)
        {
            result.has_unresolved = true;
            return true;
        }
        // The caller advances one mode per serviced step, never an all-pairs scan.
        if (subrow < modes.count)
        {
            schema::CDataValueView mode;
            PlatformDisplayModeValue value{};
            if (!view.element(modes, subrow++, mode) || !snapshot.readers->modes.read(view, mode, value))
            {
                return fail();
            }
            const bool known = baseline_fields(value, catalogue).complete();
            if (!known)
            {
                result.has_unresolved = true;
                snapshot.entities[entity].known_queries = 0u;
            }
            if ((value.known_fields >= std::extent_v<decltype(mode_masks)>) ||
                (mode_masks[value.known_fields] == UINT32_MAX))
            {
                return fail();
            }
            if (!work()) return false;
            ++mode_masks[value.known_fields];
            return record(snapshot, subject, entity, static_cast<unsigned>(EField::PlatformModeCatalogue_modes), mode,
                EBaselineImpact::informational, known, false, false, {}, true);
        }
        const SEntity& owner = snapshot.entities[entity];
        if (!owner.valid || owner.ambiguous)
        {
            result.has_unresolved = true;
            return true;
        }
        SRecord coverage;
        coverage.subject = subject;
        coverage.id = owner.id;
        coverage.entity = entity;
        coverage.group = static_cast<unsigned>(EField::PlatformDisplayModeValue_known_fields);
        coverage.coverage = true;
        coverage.unresolved = !owner.known_queries;
        coverage.key.first = static_cast<std::uint32_t>(snapshot.atoms.size());
        if (!append(snapshot, owner.key) || !number(snapshot, coverage.group))
        {
            return false;
        }
        coverage.key.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - coverage.key.first;
        coverage.values.first = static_cast<std::uint32_t>(snapshot.atoms.size());
        for (std::uint32_t mask = 0u; mask < std::extent_v<decltype(mode_masks)>; ++mask)
        {
            if (!work()) return false;
            if (!mode_masks[mask]) continue;
            SAtom value;
            value.field = coverage.group;
            value.component = mask;
            value.number = mode_masks[mask];
            if (!atom(snapshot, value)) return false;
        }
        coverage.values.count = static_cast<std::uint32_t>(snapshot.atoms.size()) - coverage.values.first;
        return count_records(1u) && (snapshot.records.push_back(coverage) || fail(schema::EDataOperationReason::allocation_failed));
    }
    schema::SDeclaration declaration;
    schema::SType type;
    if (!view.types()->declaration(row.type(), declaration) || !view.types()->type(row.type(), type))
    {
        return fail();
    }
    const std::uint32_t first = first_field(view.types()->name(declaration.name));
    for (std::uint32_t i = 0u; i < type.count; ++i)
    {
        const std::uint32_t field = first + i;
        if (k_fields[field].role != EFieldRole::value)
        {
            continue;
        }
        std::uint32_t query_id{};
        const char* provenance = nullptr;
        const EField selected = static_cast<EField>(field);
        switch (selected)
        {
            case EField::PlatformAdapter_label: case EField::PlatformDisplay_label:
            {
                provenance = "label_query_id";
                break;
            }
            case EField::PlatformDisplay_connection:
            {
                provenance = "connection_query_id";
                break;
            }
            case EField::PlatformDisplay_available: case EField::PlatformDisplay_active: case EField::PlatformDisplay_native_flags:
            {
                provenance = "state_query_id";
                break;
            }
            case EField::PlatformDisplaySource_active: case EField::PlatformDisplaySource_native_flags:
            {
                provenance = "topology_query_id";
                break;
            }
            case EField::PlatformDisplaySource_desktop_attached: case EField::PlatformDisplaySource_primary:
            {
                provenance = "annotation_query_id";
                break;
            }
            case EField::PlatformDisplayPath_native_flags:
            {
                provenance = "query_id";
                break;
            }
            default:
            {
                break;
            }
        }
        schema::CDataValueView value;
        if (!view.member(row, CStringView{ k_fields[field].name }, value))
        {
            return fail();
        }
        const bool state = (selected == EField::PlatformDisplaySource_desktop) || (selected == EField::PlatformDisplaySource_current_settings) ||
            (selected == EField::PlatformDisplayPath_signal) || (selected == EField::PlatformDisplayPath_desktop_image);
        if (state && !scalar(snapshot, value, "query_id", query_id))
        {
            return fail();
        }
        if (provenance && !scalar(snapshot, row, provenance, query_id))
        {
            return fail();
        }
        PlatformQueryResult query_value{};
        if (state && !query_id)
        {
            continue;
        }
        const bool known = (!provenance && !state) || (query_id && query(snapshot, query_id, query_value) &&
            (query_value.status == PlatformQueryStatus::success));
        const bool label = (selected == EField::PlatformAdapter_label) || (selected == EField::PlatformDisplay_label);
        if (state)
        {
            SBaselineFields coverage;
            if ((selected == EField::PlatformDisplaySource_desktop) || (selected == EField::PlatformDisplaySource_current_settings))
            {
                PlatformDesktopState desktop{};
                if (!read_row(view, value, desktop)) return fail();
                coverage = baseline_fields(desktop);
            }
            else if (selected == EField::PlatformDisplayPath_signal)
            {
                PlatformSignalState signal{};
                if (!read_row(view, value, signal))
                {
                    return fail();
                }
                coverage = baseline_fields(signal);
            }
            else
            {
                PlatformDesktopImageState image{};
                if (!read_row(view, value, image)) return fail();
                coverage = baseline_fields(image);
            }
            if (!masked_records(snapshot, subject, entity, field, value, coverage, known))
            {
                return false;
            }
        }
        else
        {
            const bool truth = (selected == EField::PlatformDisplay_active) || (selected == EField::PlatformDisplay_available) ||
                (selected == EField::PlatformDisplaySource_active) || (selected == EField::PlatformDisplaySource_primary) ||
                (selected == EField::PlatformDisplaySource_desktop_attached);
            const bool connection = selected == EField::PlatformDisplay_connection;
            std::uint32_t observation{ 1u };
            if ((truth && !read_row(view, value, observation)) ||
                (connection && !scalar(snapshot, value, "value", observation)))
            {
                return fail();
            }
            if (!record(snapshot, subject, entity, field, value,
                (label ? EBaselineImpact::informational : EBaselineImpact::surface_configuration), known,
                false, !observation, {}, false, EGlobalScope::none, ((truth || connection) ? (observation ? 3u : 1u) : 0u)))
            {
                return false;
            }
        }
        if ((provenance || state) && !query_reference(snapshot, query_id, field))
        {
            return false;
        }
    }
    return true;
}

bool SCompareState::sort_step(SSnapshot& snapshot) noexcept
{
    const std::uint32_t count = static_cast<std::uint32_t>(snapshot.records.size());
    if (width >= count) return true;
    // Bottom-up merge sorting has a resumable cursor; each turn performs at
    // most 128 moves. Comparator failure aborts without pretending to be equal.
    for (unsigned step = 0u; (step < 128u) && (width < count); ++step)
    {
        if (!work()) return false;
        if (!merging)
        {
            merge_left = base;
            merge_mid = base + std::min(width, (count - base));
            merge_right = merge_mid;
            merge_end = merge_mid + std::min(width, (count - merge_mid));
            merge_out = base;
            merging = true;
        }
        bool take_left = merge_right == merge_end;
        if ((merge_left < merge_mid) && !take_left)
        {
            const SRecord& a = snapshot.records[snapshot.order[merge_left]];
            const SRecord& b = snapshot.records[snapshot.order[merge_right]];
            int order = compare_atoms(snapshot, a.key, snapshot, b.key);
            if (!order) order = compare_atoms(snapshot, a.values, snapshot, b.values);
            if (!healthy()) return false;
            take_left = order <= 0;
        }
        else if (merge_left == merge_mid) take_left = false;
        snapshot.scratch[merge_out++] = snapshot.order[take_left ? merge_left++ : merge_right++];
        if (merge_out == merge_end)
        {
            merging = false;
            base = merge_end;
            if (base == count)
            {
                std::swap(snapshot.order, snapshot.scratch);
                width <<= 1u;
                base = 0u;
            }
        }
    }
    return true;
}

bool SCompareState::values(const SSnapshot& snapshot, const SAtoms atoms, std::uint32_t& first, std::uint32_t& count) noexcept
{
    first = static_cast<std::uint32_t>(result.values.size());
    count = 0u;
    if (!count_records(atoms.count) || !reserve_result(result.values, (result.values.size() + atoms.count)))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < atoms.count; ++i)
    {
        if (!work()) return false;
        const SAtom& source = snapshot.atoms[atoms.first + i];
        SBaselineValue value;
        value.kind = source.kind;
        value.field = source.field;
        value.component = source.component;
        value.unsigned_value = source.number;
        value.signed_value = source.signed_number;
        value.floating_value = source.real;
        if (source.kind == EBaselineValue::text)
        {
            const std::size_t length = source.text.length();
            if (!operation.bytes_work(length) || !reserve_result(result.text, (result.text.size() + length)))
            {
                return false;
            }
            value.text_first = static_cast<std::uint32_t>(result.text.size());
            value.text_count = static_cast<std::uint32_t>(length);
            if (length && !result.text.push_back(source.text.string(), length))
            {
                return fail(schema::EDataOperationReason::allocation_failed);
            }
        }
        if (!result.values.push_back(value))
        {
            return fail(schema::EDataOperationReason::allocation_failed);
        }
        ++count;
    }
    return true;
}

bool SCompareState::difference(const SRecord* const old, const SRecord* const fresh, const EBaselineChange change) noexcept
{
    const SRecord& subject = old ? *old : *fresh;
    const bool unresolved = change == EBaselineChange::unresolved;
    result.has_unresolved |= unresolved;
    result.has_changes |= !unresolved;
    const EBaselineImpact impact = unresolved ? EBaselineImpact::new_use_not_authorised : subject.impact;
    result.invalidate_prior_environment |= impact == EBaselineImpact::invalidate_prior_environment;
    result.has_unstored_impact = true;
    result.unstored_impact = { subject.subject, impact, old ? old->id : 0u, fresh ? fresh->id : 0u, UINT32_MAX };
    if (!count_records(2u) || !reserve_result(result.differences, (result.differences.size() + 1u)) ||
        !reserve_result(result.impacts, (result.impacts.size() + 1u)))
    {
        return false;
    }
    SBaselineDifference difference;
    difference.subject = subject.subject;
    difference.change = change;
    difference.previous = old ? old->id : 0u;
    difference.candidate = fresh ? fresh->id : 0u;
    difference.field = subject.group;
    const auto copy = [&](const SSnapshot& snapshot, const SRecord* const row, std::uint32_t& first, std::uint32_t& count) noexcept
    {
        if (!row) return true;
        std::uint32_t value_first{}, value_count{};
        if (!values(snapshot, row->key, first, count) || !values(snapshot, row->values, value_first, value_count))
        {
            return false;
        }
        count += value_count;
        return true;
    };
    if (!copy(snapshots[0], old, difference.previous_first, difference.previous_count) ||
        !copy(snapshots[1], fresh, difference.candidate_first, difference.candidate_count))
    {
        return false;
    }
    const SBaselineImpact assessment{ subject.subject, impact, difference.previous, difference.candidate,
        static_cast<std::uint32_t>(result.differences.size()) };
    if (!result.differences.push_back(difference) || !result.impacts.push_back(assessment))
    {
        return false;
    }
    result.has_unstored_impact = false;
    result.unstored_impact = {};
    return true;
}

void SCompareState::finish(const bool complete) noexcept
{
    result.complete = complete && healthy() && !cancel;
    result.has_unresolved |= !result.complete;
    operation.diagnose(result.diagnostic);
    result.work_used = operation.limits().work_credits - operation.value_work().remaining();
    result.peak_storage = operation.peak_storage();
    phase = EPhase::done;
}

CBaselineComparison::CBaselineComparison() noexcept = default;
CBaselineComparison::~CBaselineComparison() noexcept = default;

bool CBaselineComparison::begin(const CBaselineReport* const previous, const CBaselineReport& candidate,
    const schema::SDataOperationLimits limits) noexcept
{
    if (m_state) return false;
    m_result = {};
    m_result.no_baseline = previous == nullptr;
    if (!candidate.ready() || (previous && !previous->ready()))
    {
        m_result.has_unresolved = true;
        m_result.diagnostic.reason = schema::EDataOperationReason::invalid_input;
        return false;
    }
    if (!m_state.emplace(limits, m_result))
    {
        m_result.has_unresolved = true;
        m_result.diagnostic.reason = schema::EDataOperationReason::allocation_failed;
        return false;
    }
    if (previous)
    {
        m_state->snapshots[0].view = &previous->view();
        m_state->snapshots[0].readers = &previous->readers();
    }
    m_state->snapshots[1].view = &candidate.view();
    m_state->snapshots[1].readers = &candidate.readers();
    if (!m_state->operation.valid() || !m_state->operation.reserve_external(m_state.memory_attribution().allocation_size))
    {
        (void)m_state->fail();
        m_state->finish(false);
        return false;
    }
    return true;
}

bool CBaselineComparison::advance() noexcept
{
    if (!m_state) return false;
    SCompareState& state = *m_state;
    if (state.phase == SCompareState::EPhase::done)
    {
        return true;
    }
    schema::detail::CDataOperationScope scope{ state.operation };
    if (state.cancel || !state.healthy())
    {
        state.finish(false);
        return false;
    }
    SSnapshot& snapshot = state.snapshots[state.side];
    bool okay{ true };
    switch (state.phase)
    {
        case SCompareState::EPhase::setup:
        {
            okay = state.setup(snapshot);
            if (++state.side == 2u)
            {
                state.side = 0u;
                state.phase = SCompareState::EPhase::entities;
            }
            break;
        }
        case SCompareState::EPhase::entities:
        {
            // Endpoint displays precede their source associations.
            static constexpr unsigned order[]{ 0u, 1u, 3u, 2u, 4u, 5u };
            const unsigned table = order[state.table];
            if (!state.row) snapshot.entity_first[table] = static_cast<std::uint32_t>(snapshot.entities.size());
            if (snapshot.view && (state.row < snapshot.tables[table].count))
            {
                okay = state.entity(snapshot, table, state.row++);
                break;
            }
            state.row = 0u;
            snapshot.entity_count[table] = static_cast<std::uint32_t>(snapshot.entities.size()) - snapshot.entity_first[table];
            if (++state.side == 2u)
            {
                state.side = 0u;
                if ((state.table == 1u) || (state.table == 2u))
                {
                    state.left = state.right = 0u;
                    state.phase = SCompareState::EPhase::correspondence;
                }
                else if (++state.table == 6u)
                {
                    state.table = 0u;
                    state.phase = SCompareState::EPhase::records;
                }
            }
            break;
        }
        case SCompareState::EPhase::correspondence:
        {
            const unsigned table = (state.table == 1u) ? 1u : 3u;
            SSnapshot& old = state.snapshots[0];
            SSnapshot& fresh = state.snapshots[1];
            for (unsigned step = 0u; (step < 64u) && (state.left < old.entity_count[table]); ++step)
            {
                if (!state.work())
                {
                    okay = false;
                    break;
                }
                if (state.right == fresh.entity_count[table])
                {
                    ++state.left;
                    state.right = 0u;
                    continue;
                }
                SEntity& a = old.entities[old.entity_first[table] + state.left];
                SEntity& b = fresh.entities[fresh.entity_first[table] + state.right++];
                bool conflict{}, comparable{};
                const bool shared = state.shared_native(old, a, fresh, b, conflict, comparable);
                const bool same = a.valid && b.valid && !state.compare_atoms(old, a.key, fresh, b.key);
                bool shared_device{};
                if (a.device_key.count && b.device_key.count)
                {
                    comparable = true;
                    shared_device = !state.compare_atoms(old, a.device_key, fresh, b.device_key);
                    if (same) conflict |= !shared_device;
                }
                if (a.valid && b.valid && !comparable)
                {
                    old.native_identity_complete = fresh.native_identity_complete = false;
                    state.result.has_unresolved = true;
                }
                if (((shared || same) && conflict) || ((shared || shared_device) && !same))
                {
                    a.ambiguous = b.ambiguous = true;
                    old.native_identity_complete = fresh.native_identity_complete = false;
                    state.result.has_unresolved = true;
                }
                if (!state.healthy())
                {
                    okay = false;
                    break;
                }
            }
            if (state.left == old.entity_count[table])
            {
                ++state.table;
                state.phase = SCompareState::EPhase::entities;
                state.left = state.right = 0u;
            }
            break;
        }
        case SCompareState::EPhase::records:
        {
            std::uint32_t count = snapshot.view ? snapshot.tables[state.table].count : 0u;
            if (snapshot.view && (state.table == 6u))
            {
                count = 1u;
                for (const char* const list : { "layers", "extensions", "queries", "associations" })
                {
                    schema::SDataRangeView range;
                    if (!member_range(*snapshot.view, snapshot.header, list, range))
                    {
                        okay = false;
                        break;
                    }
                    count = std::max(count, range.count);
                }
            }
            if (okay && (state.row < count))
            {
                const std::uint32_t previous = state.subrow;
                okay = state.records(snapshot, state.table, state.row);
                if ((state.table != 5u) || (previous == state.subrow))
                {
                    state.subrow = 0u;
                    ++state.row;
                }
                break;
            }
            state.row = 0u;
            if (++state.table == static_cast<unsigned>(ETable::count))
            {
                state.table = 0u;
                if (++state.side == 2u)
                {
                    state.side = 0u;
                    state.phase = SCompareState::EPhase::sort;
                }
            }
            break;
        }
        case SCompareState::EPhase::sort:
        {
            const std::size_t count = snapshot.records.size();
            if (snapshot.order.size() != count)
            {
                okay = state.count_records(count << 1u) && snapshot.order.resize(count) && snapshot.scratch.resize(count);
                for (std::size_t i = 0u; okay && (i < count); ++i)
                {
                    okay = state.work();
                    snapshot.order[i] = static_cast<std::uint32_t>(i);
                }
                break;
            }
            okay = state.sort_step(snapshot);
            if (state.width >= count)
            {
                state.width = 1u;
                state.base = 0u;
                state.merging = false;
                if (++state.side == 2u)
                {
                    state.side = 0u;
                    state.phase = SCompareState::EPhase::compare;
                }
            }
            break;
        }
        case SCompareState::EPhase::compare:
        {
            if (m_result.no_baseline)
            {
                state.finish(true);
                break;
            }
            const SSnapshot& old = state.snapshots[0];
            const SSnapshot& fresh = state.snapshots[1];
            for (unsigned step = 0u; okay && (step < 64u); ++step)
            {
                const SRecord* const a = (state.left < old.order.size()) ? &old.records[old.order[state.left]] : nullptr;
                const SRecord* const b = (state.right < fresh.order.size()) ? &fresh.records[fresh.order[state.right]] : nullptr;
                if (!a && !b)
                {
                    state.finish(true);
                    break;
                }
                const int order = !a ? 1 : (!b ? -1 : state.compare_atoms(old, a->key, fresh, b->key));
                if (!state.healthy())
                {
                    okay = false;
                    break;
                }
                if (!order)
                {
                    const bool unknown = a->unresolved || b->unresolved || !a->known || !b->known;
                    m_result.has_unresolved |= unknown;
                    if ((a->known && b->known) || (a->coverage && b->coverage))
                    {
                        if (state.compare_atoms(old, a->values, fresh, b->values))
                        {
                            okay = state.healthy() && state.difference(a, b,
                                ((a->coverage || b->coverage || (a->masked && b->masked && (a->present != b->present))) ?
                                    EBaselineChange::coverage : EBaselineChange::modified));
                        }
                        else if (unknown && state.healthy()) okay = state.difference(a, b, EBaselineChange::unresolved);
                    }
                    else okay = state.difference(a, b, EBaselineChange::unresolved);
                    ++state.left;
                    ++state.right;
                }
                else
                {
                    const SRecord* const row = (order < 0) ? a : b;
                    const SSnapshot& other = (order < 0) ? fresh : old;
                    const SSnapshot& source = (order < 0) ? old : fresh;
                    const bool device = (row->subject == EBaselineSubject::device) || (row->subject == EBaselineSubject::environment);
                    const bool matched_list = (row->subject == EBaselineSubject::catalogue) && (row->entity != UINT32_MAX) &&
                        (source.entities[row->entity].counterpart != UINT32_MAX);
                    const bool absence = !matched_list && (row->global_scope == EGlobalScope::none) &&
                        (device ? (other.gpu_inventory && other.gpu_identity_complete) :
                            (other.native_inventory && other.native_identity_complete));
                    // A successful empty inventory proves that every prior unit
                    // disappeared even when that prior unit had no UUID. It does
                    // not identify a replacement in a nonempty inventory.
                    const bool empty_devices = (row->subject == EBaselineSubject::device) && other.gpu_inventory &&
                        !other.tables[static_cast<unsigned>(ETable::devices)].count;
                    const bool known = empty_devices || (row->known && !row->unresolved &&
                        (absence || state.known_scope(source, *row, other)));
                    okay = state.difference(((order < 0) ? a : nullptr), ((order > 0) ? b : nullptr),
                        (known ? ((order < 0) ? EBaselineChange::removed : EBaselineChange::added) : EBaselineChange::unresolved));
                    if (order < 0) ++state.left;
                    else ++state.right;
                }
            }
            break;
        }
        case SCompareState::EPhase::done:
        {
            break;
        }
    }
    if (!okay || !state.healthy())
    {
        if (state.healthy()) (void)state.fail(schema::EDataOperationReason::allocation_failed);
        state.finish(false);
        return false;
    }
    return true;
}

void CBaselineComparison::cancel() noexcept
{
    if (m_state) m_state->cancel = true;
}

bool CBaselineComparison::finished() const noexcept
{
    return m_state ?
        (m_state->phase == SCompareState::EPhase::done) :
        (m_result.diagnostic.reason != schema::EDataOperationReason::none);
}

bool CBaselineComparison::take_result(SBaselineComparison& result) noexcept
{
    if (!finished()) return false;
    result = std::move(m_result);
    clear();
    return true;
}

void CBaselineComparison::clear() noexcept
{
    m_state.reset();
    m_result = {};
}

}   // namespace rendering::vulkan
