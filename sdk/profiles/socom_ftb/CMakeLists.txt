set(SOCOM_PROFILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# FFmpeg (LGPL-2.1+, dynamically linked): the same vendored build the VCS
# profile uses, copied into this profile so it builds without profiles/vcs
# (the public repository ships only socom_ftb); see THIRD_PARTY.md.
set(SOCOM_FFMPEG_DIR "${SOCOM_PROFILE_DIR}/third_party/ffmpeg" CACHE PATH
    "FFmpeg 7 headers, import libraries and DLLs used for ATRAC3+/H.264 decoding")

# The generated AOT corpus is local (ignored by Git) and produced from the
# user's own BOOT.BIN with:
#   psp_recomp <BOOT.BIN> --auto profiles/socom_ftb/generated 0x08804000 0x1000
#
# The 0x1000-byte unit span matters. Every unit is one C++ function, and MSVC
# silently compiles a function above its size threshold *without optimization*
# (level-4 warning C4883). At 0x4000 every unit hit it: constants multiplied at
# run time, every temporary spilled, bit_cast called out of line. At 0x1000 the
# units optimize normally and emit about a quarter of the host code per guest
# byte. /w14883 below keeps any regression visible in the build log.
file(GLOB SOCOM_GENERATED CONFIGURE_DEPENDS "${SOCOM_PROFILE_DIR}/generated/*.cpp")
if(NOT SOCOM_GENERATED)
    message(FATAL_ERROR
        "profiles/socom_ftb/generated is empty. Generate the AOT corpus first:\n"
        "  psp_recomp <GAME_WORK_ROOT>/PSP_GAME/SYSDIR/BOOT.BIN --auto profiles/socom_ftb/generated 0x08804000 0x1000")
endif()

# /Ob1 is the floor for usable AOT code: MSVC ignores __forceinline under /Ob0,
# so every ctx.gpr[N] (std::array::operator[]), aot_load32/aot_store32 and
# bit_cast becomes a real call -- measured ~6.2k operator[] calls and ~1.2k
# memory-accessor calls in a single unit, and ~30 ms of guest CPU per gameplay
# frame. /Ob1 expands only inline/__forceinline/in-class functions, which is
# exactly that set, without /Ob2's auto-inlining compile-time cost.
set(PSPRECOMP_GENERATED_INLINE_LEVEL "1" CACHE STRING
    "MSVC /Ob level for generated SOCOM AOT units (0, 1, 2 or 3)")
set_property(CACHE PSPRECOMP_GENERATED_INLINE_LEVEL PROPERTY STRINGS 0 1 2 3)
if(NOT PSPRECOMP_GENERATED_INLINE_LEVEL MATCHES "^[0-3]$")
    message(FATAL_ERROR "PSPRECOMP_GENERATED_INLINE_LEVEL must be 0, 1, 2 or 3")
endif()

if(MSVC)
    if(PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "0")
        set(SOCOM_GENERATED_MSVC_OPT "/Od")
    elseif(PSPRECOMP_GENERATED_OPT_LEVEL STREQUAL "3")
        set(SOCOM_GENERATED_MSVC_OPT "/Ox")
    else()
        set(SOCOM_GENERATED_MSVC_OPT "/O${PSPRECOMP_GENERATED_OPT_LEVEL}")
    endif()
    set(SOCOM_GENERATED_MSVC_OPTIONS
        "${SOCOM_GENERATED_MSVC_OPT};/Ob${PSPRECOMP_GENERATED_INLINE_LEVEL};/bigobj;/w14883;${PSPRECOMP_MSVC_MP_FLAG}")
    if(PSPRECOMP_LTO)
        # Keep the large generated corpus out of LTCG IR.
        string(APPEND SOCOM_GENERATED_MSVC_OPTIONS ";/GL-")
    endif()
    set_source_files_properties(${SOCOM_GENERATED} PROPERTIES COMPILE_OPTIONS
        "${SOCOM_GENERATED_MSVC_OPTIONS}")
else()
    set_source_files_properties(${SOCOM_GENERATED} PROPERTIES COMPILE_OPTIONS
        "-O${PSPRECOMP_GENERATED_OPT_LEVEL};-g0")
endif()

set(SOCOM_HOST_SOURCES
    host/socom_bootstrap_paths.cpp
    host/socom_player_paths.cpp
    host/socom_game_import.cpp
    host/socom_mods.cpp
    host/socom_texture_packs.cpp
    host/host_sampling_profiler.cpp
    host/socom_profile.cpp
    host/framebuffer_capture.cpp
    host/display_window.cpp
    host/audio_output.cpp
    host/socom_config.cpp
    host/socom_controls.cpp
    host/socom_savefile.cpp
    host/socom_fps_overlay.cpp
    host/socom_performance.cpp
    host/socom_media_decoder.cpp
    host/socom_runtime_log.cpp
    host/ge_renderer.cpp
    host/ge_gpu_backend_dx12.cpp
    host/dx12_presenter.cpp
)

function(socom_target_common target)
    target_include_directories(${target} PRIVATE
        "${SOCOM_PROFILE_DIR}/host"
        "${SOCOM_GENERATED_INCLUDE}"
        "${SOCOM_PROFILE_DIR}/generated"
        "${SOCOM_FFMPEG_DIR}/include")
    target_link_libraries(${target} PRIVATE psprecomp_core ${CMAKE_DL_LIBS})
    if(WIN32)
        foreach(SOCOM_FFMPEG_LIB avcodec avformat avutil swresample swscale)
            target_link_libraries(${target} PRIVATE "${SOCOM_FFMPEG_DIR}/lib/${SOCOM_FFMPEG_LIB}.lib")
        endforeach()
        # Cabinet: Windows Compression API (XPRESS) for the save-state slots.
        target_link_libraries(${target} PRIVATE winmm d3d12 dxgi d3dcompiler dxguid Cabinet
            bcrypt comdlg32 shell32 ole32 windowscodecs)
    endif()
    psprecomp_enable_host_avx(${target})
endfunction()

# Version and provenance compiled into the executable (logs, crash reports,
# --version, the package manifest). SOCOM_PORT_VERSION is set by
# scripts/publish_dist.ps1; the commit is the kit's (profiles/socom_ftb is
# local work on top of it, hence "dirty").
set(SOCOM_PORT_VERSION "0.0.0-dev" CACHE STRING "SOCOM FTB PC port version (SemVer)")
if(NOT SOCOM_PORT_VERSION MATCHES "^([0-9]+)[.]([0-9]+)[.]([0-9]+)(-[0-9A-Za-z.-]+)?$")
    message(FATAL_ERROR "SOCOM_PORT_VERSION must be SemVer, got '${SOCOM_PORT_VERSION}'")
endif()
set(SOCOM_VERSION_MAJOR ${CMAKE_MATCH_1})
set(SOCOM_VERSION_MINOR ${CMAKE_MATCH_2})
set(SOCOM_VERSION_PATCH ${CMAKE_MATCH_3})
find_package(Git QUIET)
set(SOCOM_KIT_COMMIT "unknown")
set(SOCOM_KIT_DIRTY "true")
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE SOCOM_KIT_COMMIT
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE SOCOM_KIT_STATUS
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(SOCOM_KIT_STATUS STREQUAL "")
        set(SOCOM_KIT_DIRTY "false")
    endif()
endif()
string(TIMESTAMP SOCOM_BUILD_DATE "%Y-%m-%dT%H:%M:%SZ" UTC)

# The variant manifest is the single source of the identities the executable
# validates (REQ-RT-001): BOOT.BIN and ISO hashes, ids. A missing or
# malformed field stops the configure step instead of building a binary that
# accepts the wrong game.
set(SOCOM_VARIANT_MANIFEST "${SOCOM_PROFILE_DIR}/config/variants/ucus98615_v101.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOCOM_VARIANT_MANIFEST}")
file(STRINGS "${SOCOM_VARIANT_MANIFEST}" SOCOM_VARIANT_LINES)
foreach(SOCOM_LINE IN LISTS SOCOM_VARIANT_LINES)
    if(SOCOM_LINE MATCHES "^id *= *\"([a-z0-9_]+)\"")
        set(SOCOM_VARIANT_ID "${CMAKE_MATCH_1}")
    elseif(SOCOM_LINE MATCHES "^disc_id *= *\"([A-Z0-9]+)\"")
        set(SOCOM_VARIANT_DISC_ID "${CMAKE_MATCH_1}")
    elseif(SOCOM_LINE MATCHES "^elf_sha256 *= *\"([0-9a-f]+)\"")
        set(SOCOM_VARIANT_BOOT_SHA256 "${CMAKE_MATCH_1}")
    elseif(SOCOM_LINE MATCHES "^iso_sha256 *= *\"([0-9a-f]+)\"")
        set(SOCOM_VARIANT_ISO_SHA256 "${CMAKE_MATCH_1}")
    endif()
endforeach()
foreach(SOCOM_FIELD SOCOM_VARIANT_ID SOCOM_VARIANT_DISC_ID SOCOM_VARIANT_BOOT_SHA256 SOCOM_VARIANT_ISO_SHA256)
    if(NOT ${SOCOM_FIELD})
        message(FATAL_ERROR "${SOCOM_VARIANT_MANIFEST}: missing ${SOCOM_FIELD}")
    endif()
endforeach()
string(LENGTH "${SOCOM_VARIANT_BOOT_SHA256}" SOCOM_HASH_LENGTH)
if(NOT SOCOM_HASH_LENGTH EQUAL 64)
    message(FATAL_ERROR "${SOCOM_VARIANT_MANIFEST}: elf_sha256 must be 64 hex digits")
endif()
set(SOCOM_GENERATED_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/socom_generated_include")
configure_file("${SOCOM_PROFILE_DIR}/host/socom_build_info.hpp.in"
               "${SOCOM_GENERATED_INCLUDE}/socom_build_info.hpp" @ONLY)
set(SOCOM_RESOURCE_DIR "${SOCOM_PROFILE_DIR}/host/resources")
set(SOCOM_WINDOWS_RESOURCES)
if(WIN32)
    configure_file("${SOCOM_RESOURCE_DIR}/socom-ftb.rc.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/socom-ftb.rc" @ONLY)
    set(SOCOM_WINDOWS_RESOURCES
        "${CMAKE_CURRENT_BINARY_DIR}/socom-ftb.rc"
        "${SOCOM_RESOURCE_DIR}/socom-ftb.manifest")
endif()

add_executable(socom_ftb
    host/main.cpp
    ${SOCOM_HOST_SOURCES}
    ${SOCOM_GENERATED}
    ${SOCOM_WINDOWS_RESOURCES}
)
set_target_properties(socom_ftb PROPERTIES
    OUTPUT_NAME "socom-ftb"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
socom_target_common(socom_ftb)
if(MSVC)
    target_compile_options(socom_ftb PRIVATE ${PSPRECOMP_MSVC_MP_FLAG})
    set_source_files_properties(host/main.cpp ${SOCOM_HOST_SOURCES}
        DIRECTORY "${SOCOM_PROFILE_DIR}" PROPERTIES COMPILE_OPTIONS
        "$<$<CONFIG:Release>:/Ob3>;$<$<CONFIG:RelWithDebInfo>:/Ob3>")
    target_link_options(socom_ftb PRIVATE /STACK:67108864)
    # A GUI program (no console window on double-click) that keeps main();
    # --console attaches one for diagnostics.
    set_target_properties(socom_ftb PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(socom_ftb PRIVATE /ENTRY:mainCRTStartup)
    # socom-ftb.map: symbol addresses for the PSPRECOMP_HOST_PROFILE sampler
    # (tools/host_profile.py). Local build artifact, never packaged.
    target_link_options(socom_ftb PRIVATE "/MAP:$<TARGET_FILE_DIR:socom_ftb>/socom-ftb.map")
endif()

add_custom_command(TARGET socom_ftb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SOCOM_PROFILE_DIR}/config/SocomFTB.ini" "$<TARGET_FILE_DIR:socom_ftb>/SocomFTB.ini")

# Public tests of the PC layer (settings, mod loader, texture packs) with
# synthetic fixtures: no game data and no generated corpus involved.
add_executable(socom_profile_tests
    tests/socom_profile_tests.cpp
    host/socom_config.cpp
    host/socom_player_paths.cpp
    host/socom_mods.cpp
    host/socom_texture_packs.cpp
    host/socom_runtime_log.cpp
    host/socom_performance.cpp)
set_target_properties(socom_profile_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
target_include_directories(socom_profile_tests PRIVATE
    "${SOCOM_PROFILE_DIR}/host" "${SOCOM_GENERATED_INCLUDE}")
if(WIN32)
    target_link_libraries(socom_profile_tests PRIVATE windowscodecs ole32 shell32)
endif()
# GE rasterizer and framebuffer tests ported from the VCS profile (TASK-G2-09)
# and the audio resampler test: the host layer without the generated corpus.
add_executable(socom_ge_tests tests/socom_ge_tests.cpp ${SOCOM_HOST_SOURCES})
set_target_properties(socom_ge_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
socom_target_common(socom_ge_tests)
add_executable(socom_audio_resampler_tests tests/audio_resampler_tests.cpp)
set_target_properties(socom_audio_resampler_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
target_include_directories(socom_audio_resampler_tests PRIVATE "${SOCOM_PROFILE_DIR}/host")
if(PSPRECOMP_BUILD_PROFILE_TESTS)
    add_test(NAME socom_profile_tests COMMAND socom_profile_tests)
    add_test(NAME socom_ge_tests COMMAND socom_ge_tests)
    add_test(NAME socom_audio_resampler_tests COMMAND socom_audio_resampler_tests)
endif()

if(WIN32)
    add_custom_command(TARGET socom_ftb POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${SOCOM_FFMPEG_DIR}/bin" "$<TARGET_FILE_DIR:socom_ftb>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SOCOM_FFMPEG_DIR}/COPYING.LGPLv2.1"
            "$<TARGET_FILE_DIR:socom_ftb>/COPYING.LGPLv2.1")
endif()
