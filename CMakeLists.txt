# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

cmake_minimum_required(VERSION 3.22)
project(MorphicEngine LANGUAGES C CXX)

# The native Visual Studio solution remains the Windows build entry point.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "This CMake build currently targets Linux only.")
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build configuration" FORCE)
endif()
if(NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Release)$" OR CMAKE_CONFIGURATION_TYPES)
    message(FATAL_ERROR "The Linux build supports single-configuration Debug and Release builds only.")
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    message(FATAL_ERROR "The Linux build supports GCC and Clang.")
endif()

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tests/input_host/check_sources.py"
        --root "${CMAKE_SOURCE_DIR}"
    COMMAND_ERROR_IS_FATAL ANY
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/tests/input_host/check_sources.py"
    "${CMAKE_SOURCE_DIR}/visual_studio/MorphicPlatform.vcxproj.filters"
    "${CMAKE_SOURCE_DIR}/visual_studio/MorphicTests.vcxproj.filters"
    "${CMAKE_SOURCE_DIR}/visual_studio/MorphicInputPlatform.vcxproj.filters")
find_package(Threads REQUIRED)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

function(morphic_sources output project_file)
    set(manifest "${CMAKE_BINARY_DIR}/sources/${output}.cmake")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/cmake_sources.py"
            "${CMAKE_SOURCE_DIR}/${project_file}" --root "${CMAKE_SOURCE_DIR}"
            --output "${manifest}"
        COMMAND_ERROR_IS_FATAL ANY
    )
    include("${manifest}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${VS_PROJECTS} "${CMAKE_SOURCE_DIR}/tools/cmake_sources.py")
    set(${output} ${VS_SOURCES} PARENT_SCOPE)
endfunction()

# Mirrors MorphicEngineSettings.props; the policy validator does not consume it.
add_library(MorphicEngineSettings INTERFACE)
target_compile_options(MorphicEngineSettings INTERFACE "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>")

morphic_sources(suite_sources external/SuiteUTF/SuiteUTF.vcxproj)
add_library(SuiteUTF STATIC ${suite_sources})
target_include_directories(SuiteUTF PUBLIC "${CMAKE_SOURCE_DIR}/external/SuiteUTF/include")
target_link_libraries(SuiteUTF PRIVATE MorphicEngineSettings)
target_compile_options(SuiteUTF PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>")
target_compile_definitions(SuiteUTF PRIVATE "$<$<CONFIG:Debug>:_DEBUG>")
set_target_properties(SuiteUTF PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)

# One archive per configuration; each final binary owns its linked runtime state.
morphic_sources(core_sources visual_studio/MorphicCore.vcxproj)
add_library(MorphicCore STATIC ${core_sources})
target_include_directories(MorphicCore PUBLIC "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/foundation")
target_compile_definitions(MorphicCore PUBLIC
    "$<$<CONFIG:Debug>:_DEBUG;MV_DEVELOPMENT_BUILD=1;MV_DEBUG_DEVELOPMENT_BUILD=1;MV_COMPILED_INFORMATION_LEVEL=3>"
    "$<$<CONFIG:Release>:MV_DEVELOPMENT_BUILD=0;MV_DEBUG_DEVELOPMENT_BUILD=0;MV_COMPILED_INFORMATION_LEVEL=1>")
# GNU-unique template statics pin a DSO even with hidden default visibility.
# Modules own independent runtime state and must be unloadable after retirement.
target_compile_options(MorphicCore PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>")
target_link_libraries(MorphicCore PUBLIC MorphicEngineSettings SuiteUTF Threads::Threads ${CMAKE_DL_LIBS})
set_target_properties(MorphicCore PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)

# Compile the vendor encoder/transcoder and Zstd once for Rendering and tests.
morphic_sources(basis_sources visual_studio/BasisUniversal.vcxproj)
add_library(BasisUniversal STATIC ${basis_sources})
target_include_directories(BasisUniversal PUBLIC "${CMAKE_SOURCE_DIR}/external/basis_universal")
target_compile_definitions(BasisUniversal PUBLIC
    BASISU_SUPPORT_SSE=0 BASISU_SUPPORT_OPENCL=0 BASISD_SUPPORT_KTX2_ZSTD=1)
target_compile_definitions(BasisUniversal PRIVATE "$<$<CONFIG:Debug>:_DEBUG>")
target_compile_options(BasisUniversal PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>")
target_link_libraries(BasisUniversal PUBLIC MorphicEngineSettings Threads::Threads)
# Zstd explicitly exports its API even under -fvisibility=hidden. Keep all
# symbols supplied by this private vendor archive inside each final binary.
target_link_options(BasisUniversal INTERFACE "LINKER:--exclude-libs,$<TARGET_FILE_NAME:BasisUniversal>")
set_target_properties(BasisUniversal PROPERTIES
    C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)

morphic_sources(policy_sources visual_studio/MorphicPolicyValidator.vcxproj)
add_executable(MorphicPolicyValidator ${policy_sources})
target_link_libraries(MorphicPolicyValidator PRIVATE Threads::Threads)
add_custom_target(MorphicPolicyCheck
    COMMAND "$<TARGET_FILE:MorphicPolicyValidator>" --root "${CMAKE_SOURCE_DIR}"
        --project LinuxCI --configuration "${CMAKE_BUILD_TYPE}" --platform x64
    DEPENDS MorphicPolicyValidator
    VERBATIM
)
add_dependencies(MorphicCore MorphicPolicyCheck)
add_dependencies(BasisUniversal MorphicPolicyCheck)

morphic_sources(pump_fixture_sources visual_studio/MorphicPumpFixture.vcxproj)
morphic_sources(lifecycle_fixture_sources visual_studio/MorphicLifecycleFixture.vcxproj)
foreach(target IN ITEMS MorphicHost MorphicExecutive MorphicRendering MorphicAudio MorphicAI MorphicPlatform MorphicTests MorphicSchemaFixture
        MorphicLifecycleExecutive MorphicLifecycleWorkerPlatform MorphicRenderingWorkersFixture
        MorphicPumpProvider MorphicPumpExecutive MorphicPumpReplacement MorphicInputPlatform MorphicInputExecutive MorphicInputSecondary)
    if(target MATCHES "^MorphicPump")
        set(target_sources ${pump_fixture_sources})
    elseif(target MATCHES "^MorphicLifecycle")
        set(target_sources ${lifecycle_fixture_sources})
    else()
        morphic_sources(target_sources "visual_studio/${target}.vcxproj")
    endif()
    if(target STREQUAL "MorphicExecutive" OR target STREQUAL "MorphicRendering" OR target STREQUAL "MorphicAudio"
            OR target STREQUAL "MorphicAI" OR target STREQUAL "MorphicPlatform" OR target STREQUAL "MorphicRenderingWorkersFixture"
            OR target MATCHES "^Morphic(Pump|Input|Lifecycle)")
        add_library(${target} SHARED ${target_sources})
        # Engine modules retain their basename and use the native library suffix.
        set_target_properties(${target} PROPERTIES PREFIX "")
    else()
        add_executable(${target} ${target_sources})
    endif()
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/foundation")
    target_link_libraries(${target} PRIVATE MorphicCore)
    # Hidden symbols preserve module-local runtime state on ELF platforms.
    set_target_properties(${target} PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
    add_dependencies(${target} MorphicPolicyCheck)
endforeach()
target_compile_definitions(MorphicLifecycleExecutive PRIVATE MV_LIFECYCLE_EXECUTIVE=1)
target_compile_definitions(MorphicLifecycleWorkerPlatform PRIVATE MV_LIFECYCLE_WORKER_PLATFORM=1)
target_compile_definitions(MorphicRenderingWorkersFixture PRIVATE MV_RENDERING_WORKER_FIXTURE=1)
target_include_directories(MorphicRenderingWorkersFixture PRIVATE "${CMAKE_SOURCE_DIR}/rendering")
target_compile_definitions(MorphicPumpProvider PRIVATE MV_PUMP_EXECUTIVE=0 MV_PUMP_REPLACEMENT=0)
target_compile_definitions(MorphicPumpExecutive PRIVATE MV_PUMP_EXECUTIVE=1 MV_PUMP_REPLACEMENT=0)
target_compile_definitions(MorphicPumpReplacement PRIVATE MV_PUMP_EXECUTIVE=1 MV_PUMP_REPLACEMENT=1)
target_include_directories(MorphicHost PRIVATE
    "${CMAKE_SOURCE_DIR}/host/module/types" "${CMAKE_SOURCE_DIR}/host")
target_include_directories(MorphicExecutive PRIVATE "${CMAKE_SOURCE_DIR}/executive")
target_include_directories(MorphicRendering PRIVATE "${CMAKE_SOURCE_DIR}/rendering" "${CMAKE_SOURCE_DIR}/rendering/module/types")
find_library(MORPHIC_XCB_LIBRARY NAMES xcb REQUIRED)
foreach(target IN ITEMS MorphicPlatform MorphicInputPlatform MorphicRendering MorphicTests MorphicPumpExecutive MorphicPumpReplacement)
    target_link_libraries(${target} PRIVATE "${MORPHIC_XCB_LIBRARY}")
endforeach()

find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
foreach(target IN ITEMS MorphicAudio MorphicTests)
    target_link_libraries(${target} PRIVATE PkgConfig::PULSE PkgConfig::ALSA)
endforeach()
pkg_check_modules(X11_INPUT REQUIRED IMPORTED_TARGET xcb-xinput xcb-xkb xkbcommon xkbcommon-x11)
pkg_check_modules(X11_REPORT REQUIRED IMPORTED_TARGET xcb-randr xcb-dri3)
foreach(target IN ITEMS MorphicPlatform MorphicInputPlatform MorphicTests)
    target_link_libraries(${target} PRIVATE PkgConfig::X11_INPUT PkgConfig::X11_REPORT)
endforeach()

target_include_directories(MorphicPlatform PRIVATE "${CMAKE_SOURCE_DIR}/platform")
target_include_directories(MorphicInputPlatform PRIVATE "${CMAKE_SOURCE_DIR}/platform")
target_compile_definitions(MorphicInputPlatform PRIVATE MV_INPUT_ACCEPTANCE=1)
target_compile_definitions(MorphicInputSecondary PRIVATE MV_INPUT_SECONDARY=1)
target_include_directories(MorphicAudio PRIVATE "${CMAKE_SOURCE_DIR}/audio")
target_include_directories(MorphicAI PRIVATE "${CMAKE_SOURCE_DIR}/ai")
add_custom_command(TARGET MorphicAudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/external/miniaudio-LICENSE.txt"
        "$<TARGET_FILE_DIR:MorphicAudio>/miniaudio-LICENSE.txt"
    VERBATIM)
target_include_directories(MorphicTests PRIVATE
    "${CMAKE_SOURCE_DIR}/tests/environment"
    "${CMAKE_SOURCE_DIR}/host" "${CMAKE_SOURCE_DIR}/executive" "${CMAKE_SOURCE_DIR}/rendering" "${CMAKE_SOURCE_DIR}/platform")

target_link_libraries(MorphicRendering PRIVATE BasisUniversal)
target_link_libraries(MorphicRenderingWorkersFixture PRIVATE BasisUniversal)
target_link_libraries(MorphicTests PRIVATE BasisUniversal)
# Drive the actual Core owner wait through controlled Linux syscall boundaries.
# The wrappers pass through outside the selected native test thread.
target_link_options(MorphicTests PRIVATE "LINKER:--wrap=eventfd" "LINKER:--wrap=eventfd_read"
    "LINKER:--wrap=eventfd_write" "LINKER:--wrap=ppoll" "LINKER:--wrap=clock_gettime")
# Inject ALSA boundary faults only in the isolated PCM fixture.
foreach(operation IN ITEMS hw_params_test_format poll_descriptors_count poll_descriptors
        poll_descriptors_revents get_params prepare start writei resume drain state)
    target_link_options(MorphicTests PRIVATE "LINKER:--wrap=snd_pcm_${operation}")
endforeach()
set(vulkan_headers_check "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/acquire_vulkan_headers.py" --verify)
execute_process(COMMAND ${vulkan_headers_check} COMMAND_ERROR_IS_FATAL ANY)
add_custom_target(MorphicVulkanHeadersCheck COMMAND ${vulkan_headers_check} VERBATIM)
foreach(target IN ITEMS MorphicRendering MorphicTests)
    add_dependencies(${target} MorphicVulkanHeadersCheck)
    target_include_directories(${target} BEFORE PRIVATE "${CMAKE_SOURCE_DIR}/build/dependencies/vulkan-headers/include")
endforeach()
set(dxc_root "${CMAKE_SOURCE_DIR}/build/dependencies/dxc")
if(NOT EXISTS "${dxc_root}/include/dxc/dxcapi.h")
    message(FATAL_ERROR "Run python3 tools/acquire_dxc.py before configuring shader support.")
endif()
target_include_directories(MorphicRendering PRIVATE "${dxc_root}/include/dxc")
target_include_directories(MorphicRenderingWorkersFixture PRIVATE "${dxc_root}/include/dxc")
target_include_directories(MorphicTests PRIVATE "${dxc_root}/include/dxc")
add_custom_command(TARGET MorphicRendering POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dxc_root}/lib/libdxcompiler.so" "$<TARGET_FILE_DIR:MorphicRendering>"
    VERBATIM)
file(GLOB dxc_licences "${dxc_root}/LICEN*.txt")
foreach(licence IN LISTS dxc_licences)
    add_custom_command(TARGET MorphicRendering POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MorphicRendering>/dxc-licences"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${licence}" "$<TARGET_FILE_DIR:MorphicRendering>/dxc-licences"
        VERBATIM)
endforeach()
set_target_properties(MorphicHost PROPERTIES OUTPUT_NAME MorphicEngine)
add_dependencies(MorphicHost MorphicExecutive MorphicRendering MorphicAudio MorphicAI MorphicPlatform)
add_dependencies(MorphicTests MorphicExecutive MorphicRendering MorphicAudio MorphicAI MorphicPlatform
    MorphicInputPlatform MorphicPumpProvider)

enable_testing()
add_test(NAME MorphicRenderingWorkers COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_SOURCE_DIR}/tests/rendering_workers/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    --output-directory "${CMAKE_BINARY_DIR}/rendering-workers/controlled")
set_tests_properties(MorphicRenderingWorkers PROPERTIES TIMEOUT 30)
add_test(NAME MorphicVulkanBootstrap COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/vulkan_audit/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    --suite bootstrap-controlled --output-directory "${CMAKE_BINARY_DIR}/vulkan-bootstrap")
add_test(NAME MorphicVulkanPipelines COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_SOURCE_DIR}/tests/vulkan_audit/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    --suite pipeline-controlled --watchdog 90 --output-directory "${CMAKE_BINARY_DIR}/logs/vulkan-pipelines")
set_tests_properties(MorphicVulkanPipelines PROPERTIES TIMEOUT 600)
add_test(NAME MorphicPolicyIncludes COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/tests/test_policy_includes.py" --binary "$<TARGET_FILE:MorphicPolicyValidator>")
set_tests_properties(MorphicPolicyIncludes PROPERTIES TIMEOUT 60)
add_test(NAME MorphicPolicyAuditing COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/tests/test_policy_auditing.py" --binary "$<TARGET_FILE:MorphicPolicyValidator>")
set_tests_properties(MorphicPolicyAuditing PROPERTIES TIMEOUT 60)
add_test(NAME MorphicOrdinary COMMAND MorphicTests -t1 --log-tag=linux-ci
    "--output-directory=${CMAKE_BINARY_DIR}/test-output")
set_tests_properties(MorphicOrdinary PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 600)
add_test(NAME MorphicPulsePlayback COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/audio/run_headless.py" --verify-pulse "$<TARGET_FILE:MorphicTests>")
set_tests_properties(MorphicPulsePlayback PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 90)
add_test(NAME MorphicAlsaPlayback COMMAND MorphicTests --audio-private-alsa --log-tag=alsa-private)
set_tests_properties(MorphicAlsaPlayback PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30
    ENVIRONMENT "ALSA_CONFIG_PATH=tests/audio/private-alsa.conf;MORPHIC_AUDIO_ALSA_PCM=morphic_private")
add_test(NAME MorphicOwnerWaitNative COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/owner_wait/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/owner-wait")
set_tests_properties(MorphicOwnerWaitNative PROPERTIES TIMEOUT 180)
add_test(NAME MorphicThreadPackage COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/thread_package/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/thread-package")
set_tests_properties(MorphicThreadPackage PROPERTIES TIMEOUT 180)
add_test(NAME MorphicConnectionRetention COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/connection_retention/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/connection-retention")
set_tests_properties(MorphicConnectionRetention PROPERTIES TIMEOUT 180)
add_test(NAME MorphicLifecycleRetention COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/lifecycle_retention/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/lifecycle-retention")
set_tests_properties(MorphicLifecycleRetention PROPERTIES TIMEOUT 210)
add_test(NAME MorphicConnectionEstablishment COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/connection_establishment/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/connection-establishment")
set_tests_properties(MorphicConnectionEstablishment PROPERTIES TIMEOUT 450)
add_test(NAME MorphicCommunicationFacade COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/communication_facade/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/communication-facade")
set_tests_properties(MorphicCommunicationFacade PROPERTIES TIMEOUT 120)
add_test(NAME MorphicConnectionRequests COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/connection_requests/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/connection-requests")
set_tests_properties(MorphicConnectionRequests PROPERTIES TIMEOUT 330)
add_test(NAME MorphicSchemaCompletion COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/schema_completion/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/schema-completion")
set_tests_properties(MorphicSchemaCompletion PROPERTIES TIMEOUT 820)
add_test(NAME MorphicSchemaPrepare COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tests/schema_prepare/run_tests.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/schema-prepare")
set_tests_properties(MorphicSchemaPrepare PROPERTIES TIMEOUT 320)
# Controlled acceptance-fixture regressions are routine, but use independent
# processes so each DLL bootstrap/installation has its own lifetime.
add_test(NAME MorphicX11Headless COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_SOURCE_DIR}/tests/host_pump/run_x11.py" --engine "$<TARGET_FILE:MorphicHost>"
    "--output-directory=${CMAKE_BINARY_DIR}/host-pump" --mode headless)
set_tests_properties(MorphicX11Headless PROPERTIES TIMEOUT 60)

foreach(fixture_case IN ITEMS pump-executive)
    add_test(NAME MorphicExecutionFixture-${fixture_case} COMMAND MorphicTests -t1
        "--${fixture_case}" "--log-tag=fixture-${fixture_case}"
        "--output-directory=${CMAKE_BINARY_DIR}/execution-fixtures/${fixture_case}")
    set_tests_properties(MorphicExecutionFixture-${fixture_case} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120 LABELS "execution-fixtures")
endforeach()
add_test(NAME MorphicReflectionArenaFatal COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/tests/test_reflection_arena_fatal.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/reflection-arena-fatal")
set_tests_properties(MorphicReflectionArenaFatal PROPERTIES TIMEOUT 120)
add_test(NAME MorphicEndpointFixtureFatal COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_SOURCE_DIR}/tools/tests/test_endpoint_fixture_fatal.py" --binary "$<TARGET_FILE:MorphicTests>"
    "--output-directory=${CMAKE_BINARY_DIR}/endpoint-fixture-fatal")
set_tests_properties(MorphicEndpointFixtureFatal PROPERTIES TIMEOUT 30)
foreach(workers IN ITEMS 1 2)
    add_test(NAME MorphicAILifecycle${workers}Worker COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/tests/module_lifecycle/ai_lifecycle.py" --engine "$<TARGET_FILE:MorphicHost>"
        --output-directory "${CMAKE_BINARY_DIR}/logs/ai-lifecycle" --host-workers ${workers})
    set_tests_properties(MorphicAILifecycle${workers}Worker PROPERTIES TIMEOUT 45)
    add_test(NAME MorphicRenderingWorkersHost${workers}Worker COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_SOURCE_DIR}/tests/rendering_workers/run_process.py" --engine "$<TARGET_FILE:MorphicHost>"
        --output-directory "${CMAKE_BINARY_DIR}/rendering-workers" --host-workers ${workers})
    set_tests_properties(MorphicRenderingWorkersHost${workers}Worker PROPERTIES TIMEOUT 300)
    foreach(input_case IN ITEMS lifecycle pressure transitions history-freshness work-pressure second-consumer shutdown-blocked ingress-loss acquisition-cleanup source-cleanup load-smoke)
        add_test(NAME MorphicInputHost-${input_case}-${workers}Worker COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_SOURCE_DIR}/tests/input_host/run_tests.py" --engine "$<TARGET_FILE:MorphicHost>"
            "--output-directory=${CMAKE_BINARY_DIR}/input-host" --host-workers ${workers} --case ${input_case} --rate 120)
        set_tests_properties(MorphicInputHost-${input_case}-${workers}Worker PROPERTIES TIMEOUT 150)
    endforeach()
    foreach(source IN ITEMS evdev-empty evdev-denied evdev-delivery)
        add_test(NAME MorphicInputHost-${source}-${workers}Worker COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tests/input_host/run_tests.py" --engine "$<TARGET_FILE:MorphicHost>"
            "--output-directory=${CMAKE_BINARY_DIR}/input-host" --host-workers ${workers} --source ${source})
        set_tests_properties(MorphicInputHost-${source}-${workers}Worker PROPERTIES TIMEOUT 150)
    endforeach()
    add_test(NAME MorphicHostPump${workers}Worker COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/host_pump/run_tests.py" --engine "$<TARGET_FILE:MorphicHost>"
        "--output-directory=${CMAKE_BINARY_DIR}/host-pump" --host-workers ${workers})
    set_tests_properties(MorphicHostPump${workers}Worker PROPERTIES TIMEOUT 480)
    add_test(NAME MorphicHostAcceptance${workers}Worker COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tests/texture/run_tests.py" --engine "$<TARGET_FILE:MorphicHost>"
        "--output-directory=${CMAKE_BINARY_DIR}/host-acceptance" --host-workers ${workers})
    set_tests_properties(MorphicHostAcceptance${workers}Worker PROPERTIES TIMEOUT 150)
endforeach()
