
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    MorphicTests.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    21 Oct 26

#include <iostream>
#include <cstring>

#include "tests/environment/test_environment.hpp"
#include "tests/environment/test_paths.hpp"
#include "tests/main/run_tests.hpp"
#include "tests/test_suites/ShaderReflection_test_suite.hpp"
#include "tests/test_suites/TBulkTransport_test_suite.hpp"
#include "tests/test_suites/HostPump_test_suite.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"
#include "tests/test_suites/TextureService_test_suite.hpp"
#include "tests/test_suites/TextureBatch_test_suite.hpp"
#include "tests/test_suites/BundleService_test_suite.hpp"
#include "tests/test_suites/ErasedOwner_test_suite.hpp"
#include "tests/test_suites/SchemaReference_test_cases.hpp"
#include "tests/test_suites/Schema_test_suite.hpp"
#include "tests/test_suites/SchemaModel_test_cases.hpp"
#include "tests/test_suites/SchemaTraversal_test_cases.hpp"
#include "tests/test_suites/TimedWait_test_suite.hpp"
#include "tests/test_suites/HostWait_test_cases.hpp"
#include "tests/test_suites/ThreadPackage_test_cases.hpp"
#include "tests/test_suites/ConnectionRetention_test_cases.hpp"
#include "tests/test_suites/LifecycleRetention_test_cases.hpp"
#include "tests/test_suites/ConnectionEstablishment_test_cases.hpp"
#include "tests/test_suites/CommunicationFacade_test_cases.hpp"
#include "tests/test_suites/ConnectionRequests_test_cases.hpp"
#include "tests/test_suites/SchemaCompletion_test_cases.hpp"
#include "tests/test_suites/SchemaPrepare_test_cases.hpp"
#include "tests/test_suites/File_test_suite.hpp"

int run_schema_process_focused();
int run_module_preamble_focused();
int run_rendering_workers();
int run_vulkan_bootstrap(const char* const scenario);
int run_vulkan_audit(const char* const scenario);
int run_host_control_pressure_focused();
int run_host_binding_failure_focused();
int run_host_observation_focused();
int run_platform_execution_focused();
int run_endpoint_fixture_fatal();
int run_host_services_focused();
int run_host_maintenance_focused();
int run_bundle_request_focused();
int run_backing_file_tests();
int run_lifecycle_service_focused();
int run_lifecycle_executive_focused();
int run_pump_executive_focused();
int run_pump_credits_focused();
int run_pump_borrow_focused();
int run_pump_close_focused();
int run_pump_notification_focused();
int run_pump_modal_focused();
int run_pump_schema_focused();
int run_pump_platform_shell_focused();
int run_pump_report_focused();
int run_pump_report_injected_focused();
int run_input_source_focused();
int run_input_freeze_focused();
int run_platform_input_freeze_focused();
int run_platform_availability_input_focused();
int run_input_borrow_focused();
int run_input_installation_focused();
int run_input_secondary_focused();
int run_input_unexpected_close_focused();
int run_input_availability_admission();
int run_pump_native_focused();
int run_platform_window_focused();
int run_platform_device_window_focused(const bool loss);
int run_platform_device_reuse_focused(const unsigned group);
int run_platform_report_focused();
int run_platform_input_focused();
int run_platform_input_shutdown_focused();
int run_platform_native_tests();
int run_platform_input_native(const bool interactive);
int run_platform_controller_native(const bool interactive);

int main(const int argc, char** const argv)
{
    if (should_print_usage(argc, argv))
    {
        print_usage();
        return 0;
    }
    const char* log_tag = nullptr;
    if (!parse_log_tag(argc, argv, log_tag))
    {
        std::cerr <<
            "Invalid --log-tag. Use --log-tag=<value> with 1-48 ASCII letters, digits, '.', '_' or '-'.\n";
        return 2;
    }
    const char* output_directory = nullptr;
    if (!parse_output_directory(argc, argv, output_directory))
    {
        std::cerr <<
            "Invalid --output-directory. Use --output-directory=<path>.\n";
        return 2;
    }
    if (!test_environment::initialise_paths(
        (argc > 0) ? argv[0] : nullptr, log_tag, output_directory))
    {
        std::cerr << "MorphicTests could not initialise repository paths and log output.\n";
        return 1;
    }
    std::cout << "MorphicTests logs: " << test_environment::log_path_pattern() << '\n';
    if (!test_environment::install())
    {
        std::cerr << "MorphicTests could not install its executable environment.\n";
        return 1;
    }

    for (int i = 1; i < argc; ++i)
    {
        constexpr char schema_completion_prefix[] = "--schema-completion=";
        if (std::strncmp(argv[i], schema_completion_prefix, (sizeof(schema_completion_prefix) - 1u)) == 0)
        {
            const int result = run_schema_completion_tests(argv[i] + (sizeof(schema_completion_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char schema_prepare_prefix[] = "--schema-prepare=";
        if (std::strncmp(argv[i], schema_prepare_prefix, (sizeof(schema_prepare_prefix) - 1u)) == 0)
        {
            const int result = run_schema_prepare_tests(argv[i] + (sizeof(schema_prepare_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char requests_prefix[] = "--connection-requests=";
        if (std::strncmp(argv[i], requests_prefix, (sizeof(requests_prefix) - 1u)) == 0)
        {
            const int result = run_connection_request_tests(argv[i] + (sizeof(requests_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char facade_prefix[] = "--communication-facade=";
        if (std::strncmp(argv[i], facade_prefix, (sizeof(facade_prefix) - 1u)) == 0)
        {
            const int result = run_communication_facade_tests(argv[i] + (sizeof(facade_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char establishment_prefix[] = "--connection-establishment=";
        if (std::strncmp(argv[i], establishment_prefix, (sizeof(establishment_prefix) - 1u)) == 0)
        {
            const int result = run_connection_establishment_tests(argv[i] + (sizeof(establishment_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char lifecycle_prefix[] = "--lifecycle-retention=";
        if (std::strncmp(argv[i], lifecycle_prefix, (sizeof(lifecycle_prefix) - 1u)) == 0)
        {
            const int result = run_lifecycle_retention_tests(argv[i] + (sizeof(lifecycle_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char connection_prefix[] = "--connection-retention=";
        if (std::strncmp(argv[i], connection_prefix, (sizeof(connection_prefix) - 1u)) == 0)
        {
            const int result = run_connection_retention_tests(argv[i] + (sizeof(connection_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char package_prefix[] = "--thread-package=";
        if (std::strncmp(argv[i], package_prefix, (sizeof(package_prefix) - 1u)) == 0)
        {
            const int result = run_thread_package_tests(argv[i] + (sizeof(package_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        constexpr char owner_wait_prefix[] = "--owner-wait-native=";
        if (std::strncmp(argv[i], owner_wait_prefix, (sizeof(owner_wait_prefix) - 1u)) == 0)
        {
            const int result = run_owner_wait_native_tests(argv[i] + (sizeof(owner_wait_prefix) - 1u));
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--timed-wait") == 0)
        {
            const int result = run_timed_wait_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--schema-process") == 0)
        {
            const int result = run_schema_process_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--schema-traversal") == 0)
        {
            const int result = run_schema_traversal_tests();
            if (!test_environment::is_clean()) return 1;
            return result;
        }
        if (std::strcmp(argv[i], "--schema") == 0)
        {
            const int model_result = run_schema_model_tests();
            const int result = model_result + run_schema_tests();
            if (!test_environment::is_clean()) return 1;
            return result;
        }
        if (std::strcmp(argv[i], "--schema-references") == 0)
        {
            const int result = run_schema_reference_tests();
            if (!test_environment::is_clean()) return 1;
            return result;
        }
        if (std::strcmp(argv[i], "--bulk-transport") == 0)
        {
            const int result = run_bulk_transport_tests();
            if (!test_environment::is_clean()) return 1;
            return result;
        }
        if (std::strcmp(argv[i], "--platform-report") == 0)
        {
            const int result = run_platform_report_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--erased-owner") == 0)
        {
            return run_erased_owner_tests();
        }
        if (std::strcmp(argv[i], "--host-endpoints") == 0)
        {
            return run_host_pump_tests();
        }
        if (std::strcmp(argv[i], "--endpoint-fixture-fatal") == 0)
        {
            return run_endpoint_fixture_fatal();
        }
        if (std::strcmp(argv[i], "--host-services") == 0)
        {
            const int result = run_host_services_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--bundle-service") == 0)
        {
            const int result = run_bundle_service_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--bundle-requests") == 0)
        {
            const int result = run_bundle_request_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--host-file") == 0)
        {
            const int result = run_backing_file_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--native-files") == 0)
        {
            const int result = run_file_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--host-maintenance") == 0)
        {
            const int result = run_host_maintenance_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--audio") == 0)
        {
            return run_audio_tests();
        }
        constexpr char qualify[] = "--audio-qualify=";
        if (std::strncmp(argv[i], qualify, (sizeof(qualify) - 1u)) == 0)
        {
            unsigned minutes = 1u;
            for (int arg = 1; arg < argc; ++arg)
            {
                if (!std::strcmp(argv[arg], "--audio-minutes=5")) minutes = 5u;
                else if (!std::strcmp(argv[arg], "--audio-minutes=30")) minutes = 30u;
                else if (!std::strncmp(argv[arg], "--audio-minutes", 15u)) return 1;
            }
            return qualify_audio((argv[i] + (sizeof(qualify) - 1u)), minutes);
        }
#if MV_PLATFORM_LINUX
        if (std::strcmp(argv[i], "--audio-private-alsa") == 0)
        {
            return run_private_alsa_tests();
        }
        if (std::strcmp(argv[i], "--audio-private-pulse") == 0)
        {
            return run_private_pulse_tests();
        }
#endif
        if (std::strcmp(argv[i], "--texture-service") == 0)
        {
            return run_texture_service_tests();
        }
        if (std::strcmp(argv[i], "--host1a1-pressure") == 0)
        {
            const int result = run_host_control_pressure_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--host1a1-failure") == 0)
        {
            const int result = run_host_binding_failure_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--host1a1-observation") == 0)
        {
            const int result = run_host_observation_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--module-preamble") == 0)
        {
            const int result = run_module_preamble_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--platform-execution") == 0)
        {
            const int result = run_platform_execution_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--lifecycle-executive") == 0)
        {
            const int result = run_lifecycle_executive_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-executive") == 0)
        {
            const int result = run_pump_executive_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-credits") == 0)
        {
            const int result = run_pump_credits_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-borrow") == 0)
        {
            const int result = run_pump_borrow_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-close") == 0)
        {
            const int result = run_pump_close_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-notification") == 0)
        {
            const int result = run_pump_notification_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-modal") == 0)
        {
            const int result = run_pump_modal_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-schema") == 0)
        {
            const int result = run_pump_schema_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-platform-shell") == 0)
        {
            const int result = run_pump_platform_shell_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-report") == 0)
        {
            const int result = run_pump_report_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-report-injected") == 0)
        {
            const int result = run_pump_report_injected_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--pump-native-custody") == 0)
        {
            const int result = run_pump_native_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-freeze-cleanup") == 0)
        {
            const int result = run_input_freeze_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--platform-availability-input") == 0)
        {
            const int result = run_platform_availability_input_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--platform-input-freeze") == 0)
        {
            const int result = run_platform_input_freeze_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-source-custody") == 0)
        {
            const int result = run_input_source_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-borrow-custody") == 0)
        {
            const int result = run_input_borrow_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-installation-cleanup") == 0)
        {
            const int result = run_input_installation_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-unexpected-close") == 0)
        {
            const int result = run_input_unexpected_close_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-availability-admission") == 0)
        {
            const int result = run_input_availability_admission();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--input-secondary-cleanup") == 0)
        {
            const int result = run_input_secondary_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--lifecycle-service") == 0)
        {
            const int result = run_lifecycle_service_focused();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--rendering-workers") == 0)
        {
            const int result = run_rendering_workers();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--shader-reflection") == 0)
        {
            const int result = run_shader_reflection_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if ((std::strcmp(argv[i], "--vulkan-bootstrap") == 0) && ((i + 1) < argc))
        {
            const int result = run_vulkan_bootstrap(argv[i + 1]);
            return test_environment::is_clean() ? result : 1;
        }
        if ((std::strcmp(argv[i], "--vulkan-audit") == 0) && ((i + 1) < argc))
        {
            const int result = run_vulkan_audit(argv[i + 1]);
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--texture-batch") == 0)
        {
            const int result = run_texture_batch_tests();
            return test_environment::is_clean() ? result : 1;
        }
        if (std::strcmp(argv[i], "--platform-input-shutdown") == 0)
        {
            return run_platform_input_shutdown_focused();
        }
        if (std::strcmp(argv[i], "--platform-window") == 0) return run_platform_window_focused();
        if (std::strcmp(argv[i], "--platform-device-window") == 0)
        {
            return run_platform_device_window_focused(false);
        }
        if (std::strcmp(argv[i], "--platform-device-window-loss") == 0)
        {
            return run_platform_device_window_focused(true);
        }
        if (std::strcmp(argv[i], "--platform-device-reuse-0") == 0)
        {
            return run_platform_device_reuse_focused(0u);
        }
        if (std::strcmp(argv[i], "--platform-device-reuse-1") == 0)
        {
            return run_platform_device_reuse_focused(1u);
        }
        if (std::strcmp(argv[i], "--platform-device-reuse-2") == 0)
        {
            return run_platform_device_reuse_focused(2u);
        }
        if (std::strcmp(argv[i], "--platform-device-reuse-3") == 0)
        {
            return run_platform_device_reuse_focused(3u);
        }
        if (std::strcmp(argv[i], "--platform-input") == 0)
        {
            return run_platform_input_focused();
        }
        if (std::strcmp(argv[i], "--platform-native") == 0) return run_platform_native_tests();
        if (std::strcmp(argv[i], "--platform-input-native") == 0) return run_platform_input_native(false);
        if (std::strcmp(argv[i], "--platform-input-interactive") == 0) return run_platform_input_native(true);
        if (std::strcmp(argv[i], "--platform-controller-native") == 0)
        {
            return run_platform_controller_native(false);
        }
        if (std::strcmp(argv[i], "--platform-controller-interactive") == 0)
        {
            return run_platform_controller_native(true);
        }
        constexpr char prefix[] = "--reflection-arena-fatal=";
        if (std::strncmp(argv[i], prefix, sizeof(prefix) - 1u) == 0)
        {
            return run_shader_reflection_arena_fatal(argv[i] + sizeof(prefix) - 1u);
        }
    }
    const int result = run_tests(parse_test_run_mode(argc, argv));
    if (!test_environment::is_clean())
    {
        std::cerr << "MorphicTests finished with residual service or memory state.\n";
        return (result == 0) ? 1 : result;
    }
    return result;
}
