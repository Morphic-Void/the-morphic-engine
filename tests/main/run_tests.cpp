
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    run_tests.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    24 Apr 26

#include "tests/main/run_tests.hpp"
#include "tests/test_suites/AssetRepository_test_suite.hpp"
#include "tests/test_suites/FilesystemImage_test_suite.hpp"
#include "tests/test_suites/File_test_suite.hpp"
#include "tests/test_suites/AsyncState_test_suite.hpp"
#include "tests/test_suites/TimedWait_test_suite.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"
#include "tests/test_suites/HostWorkers_test_suite.hpp"
#include "tests/test_suites/HostPump_test_suite.hpp"
#include "tests/test_suites/TextureService_test_suite.hpp"
#include "tests/test_suites/BundleService_test_suite.hpp"
#include "tests/test_suites/BundleRequests_test_suite.hpp"
#include "tests/test_suites/TextureBatch_test_suite.hpp"
#include "tests/test_suites/ShaderReflection_test_suite.hpp"
#include "tests/test_suites/ShaderConditioning_test_suite.hpp"
#include "tests/test_suites/BakedDocument_test_suite.hpp"
#include "tests/test_suites/BakedDocumentTransfer_test_suite.hpp"
#include "tests/test_suites/Bundle_test_suite.hpp"
#include "tests/test_suites/BundleBuilder_test_suite.hpp"
#include "tests/test_suites/ByteBuffers_test_suite.hpp"
#include "tests/test_suites/BumpBuffer_test_suite.hpp"
#include "tests/test_suites/BuddyAllocator_test_suite.hpp"
#include "tests/test_suites/BuddyAllocatorChain_test_suite.hpp"
#include "tests/test_suites/TrackedAllocator_test_suite.hpp"
#include "tests/test_suites/HybridAllocator_test_suite.hpp"
#include "tests/test_suites/ContainerContexts_test_suite.hpp"
#include "tests/test_suites/PermutationValidation_test_suite.hpp"
#include "tests/test_suites/CMemoryToken_test_suite.hpp"
#include "tests/test_suites/CMemoryView_test_suite.hpp"
#include "tests/test_suites/DebugService_test_suite.hpp"
#include "tests/test_suites/DocumentWriter_test_suite.hpp"
#include "tests/test_suites/Schema_test_suite.hpp"
#include "tests/test_suites/SchemaModel_test_cases.hpp"
#include "tests/test_suites/DocumentStructure_test_suite.hpp"
#include "tests/test_suites/DocumentParser_test_suite.hpp"
#include "tests/test_suites/ErasedPod_test_suite.hpp"
#include "tests/test_suites/ImageView_test_suite.hpp"
#include "tests/test_suites/LiveDocument_test_suite.hpp"
#include "tests/test_suites/ErasedOwner_test_suite.hpp"
#include "tests/test_suites/MessageHelpers_test_suite.hpp"
#include "tests/test_suites/MovableSlots_test_suite.hpp"
#include "tests/test_suites/StringBuffers_test_suite.hpp"
#include "tests/test_suites/SystemTypeIdentity_test_suite.hpp"
#include "tests/test_suites/TInstance_test_suite.hpp"
#include "tests/test_suites/ExecutionInstance_test_suite.hpp"
#include "tests/test_suites/TProcessLifetime_test_suite.hpp"
#include "tests/test_suites/TOrderedCollection_test_suite.hpp"
#include "tests/test_suites/TPodFifo_test_suite.hpp"
#include "tests/test_suites/TPodVector_test_suite.hpp"
#include "tests/test_suites/TVector_test_suite.hpp"
#include "tests/test_suites/TUnorderedCollection_test_suite.hpp"
#include "tests/test_suites/TOrderedSlotManager_test_harness.hpp"
#include "tests/test_suites/TUnorderedSlotManager_test_harness.hpp"
#include "tests/test_suites/TextLinter_test_suite.hpp"
#include "tests/test_suites/TQueueTransport_test_suite.hpp"
#include "tests/test_suites/TMpmcTransport_test_suite.hpp"
#include "tests/test_suites/TRingTransport_test_suite.hpp"
#include "tests/test_suites/TBulkTransport_test_suite.hpp"
#include "tests/test_suites/TOwningTransport_test_suite.hpp"
#include "tests/environment/test_environment.hpp"
#include "debug/log_path.hpp"

#include <cstring>
#include <iostream>
#include <string>

namespace
{
bool starts_with(const std::string& value, const char* prefix)
{
    const std::size_t prefix_length = std::strlen(prefix);
    return value.size() >= prefix_length && std::memcmp(value.data(), prefix, prefix_length) == 0;
}

bool is_help_argument(const std::string& argument)
{
    return
        argument == "-?" ||
        argument == "/?" ||
        argument == "-h" ||
        argument == "--help" ||
        argument == "-help" ||
        argument == "/help";
}

bool parse_test_mode_value(const std::string& value, ETestRunMode& out_mode)
{
    if (value == "0")
    {
        out_mode = ETestRunMode::none;
        return true;
    }
    if (value == "1")
    {
        out_mode = ETestRunMode::core;
        return true;
    }
    if (value == "2")
    {
        out_mode = ETestRunMode::moderate;
        return true;
    }
    if (value == "3")
    {
        out_mode = ETestRunMode::full;
        return true;
    }
    return false;
}

template<typename F>
int run_isolated_suite(const char* const name, F&& run)
{
    if (!test_environment::is_clean())
    {
        std::cerr << name << ": dirty test environment before suite\n";
        return 1;
    }
    const int result = run();
    if (!test_environment::is_clean())
    {
        std::cerr << name << ": residual service or memory state after suite\n";
        return (result == 0) ? 1 : result;
    }
    return result;
}
}

bool should_print_usage(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        if (is_help_argument(argument))
        {
            return true;
        }
    }

    return false;
}

void print_usage()
{
    std::cout <<
        "Usage: MorphicTests [options]\n"
        "\n"
        "Options:\n"
        "  -?, /?, -h, --help, -help, /help\n"
        "               Show this usage summary\n"
        "  -t0          Skip all tests\n"
        "  -t1          Run core tests only (no expensive harness work)\n"
        "  -t2          Run moderate tests (current default)\n"
        "  -t3          Run full expensive tests\n"
        "  --tests=<0-3>\n"
        "               Long-form equivalent of -t0..-t3\n"
        "  --bulk-transport   Run focused TBulk transport regressions\n"
        "  --schema           Run schema regression tests\n"
        "  --schema-process   Run schema shared-budget preservation checks\n"
        "  --schema-completion=<case>  Run a bounded schema service completion case\n"
        "  --schema-prepare=<case>  Run a bounded schema preparation case\n"
        "  --schema-references  Run focused text/span regressions\n"
        "  --schema-traversal   Run bounded traversal/depth regressions\n"
        "  --platform-report  Run focused portable report capture tests\n"
        "  --erased-owner     Run owning-message and Executive initialization regressions\n"
        "  --host-endpoints   Run common Host endpoint and provider regressions\n"
        "  --host-services    Run focused common service/router/coordinator regressions\n"
        "  --host-maintenance Run package notification startup rejection checks\n"
        "  --bundle-requests  Run current bundle/file/schema worker requests\n"
        "  --lifecycle-service Run lifecycle service obligation checks\n"
        "  --lifecycle-executive Run lifecycle Executive request retention\n"
        "  --bundle-service   Run Host bundle and acquisition regressions\n"
        "  --audio            Run hardware-free Audio regressions\n"
        "  --texture-service  Run Rendering resource and batch regressions\n"
        "  --module-preamble  Run common module execution regressions\n"
        "  --platform-execution  Run Windows acceptance DLL report-stop checks\n"
        "  --rendering-workers  Run Rendering worker lifecycle checks\n"
        "  --shader-reflection  Run current shader reflection checks\n"
        "  --vulkan-bootstrap CASE  Run one controlled Vulkan bootstrap or access case\n"
        "  --texture-batch  Run Rendering batch checks\n"
        "  --platform-window  Run focused portable window/Host tests\n"
        "  --platform-input   Run synthetic portable input/Host tests\n"
        "  --timed-wait       Run awake-clock and timed-wait tests\n"
        "  --connection-establishment=<case>  Run establishment/cleanup checks (use tests/connection_establishment/run_tests.py)\n"
        "  --communication-facade=<case>  Run communication facade checks (use tests/communication_facade/run_tests.py)\n"
        "  --connection-requests=<case>  Run connection request checks (use tests/connection_requests/run_tests.py)\n"
        "  --lifecycle-retention=<case>  Run preamble pressure/stale-control checks (use tests/lifecycle_retention/run_tests.py)\n"
        "  --connection-retention=<case>  Run POD/bulk lifetime checks (use tests/connection_retention/run_tests.py)\n"
        "  --thread-package=<case>     Run package lifetime checks (use tests/thread_package/run_tests.py)\n"
        "  --owner-wait-native=<case>  Run signal/release/publication/message/signal-messages (use tests/owner_wait/run_tests.py)\n"
        "  --platform-native  Explicit Windows visible-window/modal acceptance\n"
        "  --platform-input-native  Windows desktop native-message acceptance\n"
        "  --platform-input-interactive  30-second physical desktop observation\n"
        "  --platform-controller-native  Windows GameInput startup/pipe smoke\n"
        "  --platform-controller-interactive  120-second multi-controller observation\n"
        "  --log-tag=<value>\n"
        "               Add a 1-48 character disambiguation tag to test logs\n"
        "  --output-directory=<path>\n"
        "               Write test output beneath the supplied directory\n";
}

bool parse_log_tag(const int argc, char** const argv, const char*& log_tag)
{
    constexpr char prefix[] = "--log-tag=";
    log_tag = nullptr;
    for (int index = 1; index < argc; ++index)
    {
        const char* const argument = argv[index];
        if ((argument != nullptr) &&
            (std::strncmp(argument, prefix, sizeof(prefix) - 1u) == 0))
        {
            const char* const candidate = argument + (sizeof(prefix) - 1u);
            if ((log_tag != nullptr) || !debug_system::is_valid_log_tag(candidate))
            {
                return false;
            }
            log_tag = candidate;
        }
        else if ((argument != nullptr) && (std::strcmp(argument, "--log-tag") == 0))
        {
            return false;
        }
    }
    return true;
}

bool parse_output_directory(
    const int argc, char** const argv, const char*& output_directory)
{
    constexpr char prefix[] = "--output-directory=";
    output_directory = nullptr;
    for (int index = 1; index < argc; ++index)
    {
        const char* const argument = argv[index];
        if ((argument != nullptr) &&
            (std::strncmp(argument, prefix, sizeof(prefix) - 1u) == 0))
        {
            const char* const candidate = argument + (sizeof(prefix) - 1u);
            if ((output_directory != nullptr) || (candidate[0] == 0))
            {
                return false;
            }
            output_directory = candidate;
        }
        else if ((argument != nullptr) &&
            (std::strcmp(argument, "--output-directory") == 0))
        {
            return false;
        }
    }
    return true;
}

ETestRunMode parse_test_run_mode(int argc, char** argv)
{
    ETestRunMode mode = ETestRunMode::moderate;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];

        if (argument.size() == 3 && starts_with(argument, "-t"))
        {
            ETestRunMode parsed_mode = mode;
            if (parse_test_mode_value(argument.substr(2), parsed_mode))
            {
                mode = parsed_mode;
            }
            continue;
        }

        if (starts_with(argument, "--tests="))
        {
            ETestRunMode parsed_mode = mode;
            if (parse_test_mode_value(argument.substr(std::strlen("--tests=")), parsed_mode))
            {
                mode = parsed_mode;
            }
            continue;
        }
    }

    return mode;
}

int run_tests(ETestRunMode mode)
{
    if (mode == ETestRunMode::none)
    {
        return 0;
    }

    int cumulative_result = 0;

    cumulative_result += run_isolated_suite("AssetRepository", &run_asset_repository_tests);
    cumulative_result += run_isolated_suite("FilesystemImage", &run_filesystem_image_tests);
    cumulative_result += run_isolated_suite("File", &run_file_tests);
    cumulative_result += run_isolated_suite("AsyncState", &run_async_state_tests);
    cumulative_result += run_isolated_suite("TimedWait", &run_timed_wait_tests);
    cumulative_result += run_isolated_suite("Audio", &run_audio_tests);
    cumulative_result += run_isolated_suite("HostWorkers", &run_host_workers_tests);
    cumulative_result += run_isolated_suite("HostPump", &run_host_pump_tests);
    cumulative_result += run_isolated_suite("TextureService", &run_texture_service_tests);
    cumulative_result += run_isolated_suite("BundleService", &run_bundle_service_tests);
    cumulative_result += run_isolated_suite("BundleRequests", &run_bundle_request_tests);
    cumulative_result += run_isolated_suite("TextureBatch", &run_texture_batch_tests);
    cumulative_result += run_isolated_suite("ShaderReflection", &run_shader_reflection_tests);
    cumulative_result += run_isolated_suite("ShaderConditioning", &run_shader_conditioning_tests);
    cumulative_result += run_isolated_suite("BakedDocument", &run_baked_document_tests);
    cumulative_result += run_isolated_suite("BakedDocumentTransfer", &run_baked_document_transfer_tests);
    cumulative_result += run_isolated_suite("Bundle", &run_bundle_tests);
    cumulative_result += run_isolated_suite("BundleBuilder", &run_bundle_builder_tests);
    cumulative_result += run_isolated_suite("DocumentWriter", &run_document_writer_tests);
    cumulative_result += run_isolated_suite("SchemaModel", &run_schema_model_tests);
    cumulative_result += run_isolated_suite("Schema", &run_schema_tests);
    cumulative_result += run_isolated_suite("DocumentStructure", &run_document_structure_tests);
    cumulative_result += run_isolated_suite("DocumentParser", &run_document_parser_tests);
    cumulative_result += run_isolated_suite("CMemoryToken", &run_memory_token_tests);
    cumulative_result += run_isolated_suite("CMemoryView", &run_memory_view_tests);
    cumulative_result += run_isolated_suite("ErasedOwner", &run_erased_owner_tests);
    cumulative_result += run_isolated_suite("MessageHelpers", &run_message_helpers_tests);
    cumulative_result += run_isolated_suite("ErasedPod", &run_erased_pod_tests);
    cumulative_result += run_isolated_suite("LiveDocument", &run_live_document_tests);
    cumulative_result += run_isolated_suite("TPodVector", &run_pod_vector_tests);
    cumulative_result += run_isolated_suite("TVector", &run_vector_tests);
    cumulative_result += run_isolated_suite("ByteBuffers", &run_byte_buffer_tests);
    cumulative_result += run_isolated_suite("BumpBuffer", &run_bump_buffer_tests);
    cumulative_result += run_isolated_suite("BuddyAllocator", &run_buddy_allocator_tests);
    cumulative_result += run_isolated_suite("BuddyAllocatorChain", &run_buddy_allocator_chain_tests);
    cumulative_result += run_isolated_suite("TrackedAllocator", &run_tracked_allocator_tests);
    cumulative_result += run_isolated_suite("HybridAllocator", &run_hybrid_allocator_tests);
    cumulative_result += run_isolated_suite("ContainerContexts", &run_container_context_tests);
    cumulative_result += run_isolated_suite("PermutationValidation", &run_permutation_validation_tests);
    cumulative_result += run_isolated_suite("ImageView", &run_image_view_tests);
    cumulative_result += run_isolated_suite("TextLinter", &run_text_linter_tests);
    cumulative_result += run_isolated_suite("TInstance", &run_instance_tests);
    cumulative_result += run_isolated_suite("ExecutionInstance", &run_execution_instance_tests);
    cumulative_result += run_isolated_suite("TProcessLifetime", &run_process_lifetime_tests);
    cumulative_result += run_isolated_suite("DebugService", &run_debug_service_tests);
    cumulative_result += run_isolated_suite("SystemTypeIdentity", &run_system_type_identity_tests);
    cumulative_result += run_isolated_suite("TPodFifo", &run_pod_fifo_tests);
    cumulative_result += run_isolated_suite("StringBuffers", &run_string_buffer_tests);
    cumulative_result += run_isolated_suite("TOrderedCollection", &run_ordered_collection_tests);
    cumulative_result += run_isolated_suite("TUnorderedCollection", &run_unordered_collection_tests);
    cumulative_result += run_isolated_suite("MovableSlots", &run_movable_slots_tests);
    cumulative_result += run_isolated_suite("TOwningTransport", &run_owning_transport_tests);
    cumulative_result += run_isolated_suite("TQueueTransport", &run_queue_transport_tests);
    cumulative_result += run_isolated_suite("TRingTransport", &run_ring_transport_tests);
    cumulative_result += run_isolated_suite("TBulkTransport", &run_bulk_transport_tests);
    cumulative_result += run_isolated_suite("TMpmcTransport", &run_mpmc_transport_tests);

    if (mode >= ETestRunMode::core)
    {
        TOrderedConfig tlex_cfg;
        tlex_cfg.run_exhaustive_delete =
            mode >= ETestRunMode::moderate;
        if (mode >= ETestRunMode::full)
        {
            tlex_cfg.run_exhaustive_insert_delete = true;
            tlex_cfg.max_insert_perms = 0;
            tlex_cfg.max_delete_perms_each_insert = 0;
        }

        cumulative_result += run_isolated_suite(
            "TOrderedSlotManager", [&tlex_cfg]() { return run_all_tests(tlex_cfg); });
    }

    if (mode >= ETestRunMode::core)
    {
        TUnorderedConfig tun_cfg;

        cumulative_result += run_isolated_suite(
            "TUnorderedSlotManager", [&tun_cfg]() { return run_all_tests(tun_cfg); });
    }

    return cumulative_result;
}
