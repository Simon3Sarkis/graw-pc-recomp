# GRAW (Xbox 360) - ReXGlue recompiled project.
#
# Two programs, as on the disc: graw.exe (default.xex: front end, multiplayer, co-op) and
# graw_campaign.exe (Yeti_Final_Xenon.exe: single-player campaign). They hand over to each other
# like the console's title relaunch (src/graw_app.h).
#
# SDK boilerplate for graw.exe lives in generated/rexglue.cmake; the campaign target below repeats
# what its rexglue_setup_target() does, for the second generated tree (campaign/generated).

cmake_minimum_required(VERSION 3.25)
project(graw LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT REXSDK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/CMakeLists.txt")
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")
    include(generated/rexglue.cmake)
else()
    if(NOT REXSDK_DIR)
        message(FATAL_ERROR "generated/rexglue.cmake is missing and REXSDK_DIR is not set. "
            "Initialize the SDK submodule (git submodule update --init --recursive) "
            "or pass -DREXSDK_DIR=<path to rexglue-sdk>.")
    endif()
    add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
    message(STATUS "generated/rexglue.cmake not found: configured the SDK only. "
        "Build the rexglue target, run codegen for both manifests, then reconfigure.")
    return()
endif()

# --- graw.exe: front end (default.xex) ---
set(GRAW_SOURCES
    src/main.cpp
    src/graw_cvars.cpp
    src/graw_hooks.cpp
    src/graw_shader_prep.cpp
    src/graw_launcher.cpp
    src/graw_icon.cpp
    src/graw_install.cpp
    src/graw_pc_menu.cpp
    src/graw_perf_overlay.cpp
    src/graw_menu_mouse.cpp
    src/graw_settings.cpp
    src/graw_debug_tools.cpp
)
if(WIN32)
    add_executable(graw WIN32 ${GRAW_SOURCES})
else()
    add_executable(graw ${GRAW_SOURCES})
endif()
rexglue_setup_target(graw GPU_PLUGINS xenos)
# xxHash (shader prep hashes), header-only, from the SDK.
set(GRAW_XXHASH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/thirdparty/xxHash")
target_include_directories(graw PRIVATE ${GRAW_XXHASH_DIR}
                                        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/thirdparty/stb)

# --- graw_campaign.exe: campaign (Yeti_Final_Xenon.exe) ---
set(GRAWSP_GEN "${CMAKE_CURRENT_SOURCE_DIR}/campaign/generated/default")
if(EXISTS "${GRAWSP_GEN}/sources.cmake")
    include("${GRAWSP_GEN}/sources.cmake")
    set(GRAWSP_GENERATED_SOURCES ${GENERATED_SOURCES})
    set_source_files_properties(${GRAWSP_GENERATED_SOURCES}
        PROPERTIES COMPILE_OPTIONS "${REXGLUE_RECOMP_OPTIONS}")

    add_custom_command(
        OUTPUT "${GRAWSP_GEN}/codegen.build.stamp" ${GRAWSP_GENERATED_SOURCES}
        COMMAND $<TARGET_FILE:rex::rexglue> codegen ${CMAKE_CURRENT_SOURCE_DIR}/campaign/grawsp_manifest.toml
        DEPFILE "${GRAWSP_GEN}/codegen.d"
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/campaign
        COMMENT "Generating recompiled code for the campaign (grawsp)"
        VERBATIM)
    add_custom_target(grawsp_codegen DEPENDS "${GRAWSP_GEN}/codegen.build.stamp")

    if(WIN32)
        add_executable(graw_campaign WIN32 src/main_campaign.cpp src/graw_cvars.cpp src/graw_campaign_hooks.cpp src/graw_campaign_aim.cpp src/graw_shader_prep.cpp src/graw_launcher.cpp src/graw_icon.cpp src/graw_install.cpp src/graw_settings.cpp src/graw_perf_overlay.cpp src/graw_menu_mouse.cpp src/graw_debug_tools.cpp)
    else()
        add_executable(graw_campaign src/main_campaign.cpp src/graw_cvars.cpp src/graw_campaign_hooks.cpp src/graw_campaign_aim.cpp src/graw_shader_prep.cpp src/graw_launcher.cpp src/graw_icon.cpp src/graw_install.cpp src/graw_settings.cpp src/graw_perf_overlay.cpp src/graw_menu_mouse.cpp src/graw_debug_tools.cpp)
    endif()
    add_library(graw_campaign_recomp OBJECT ${GRAWSP_GENERATED_SOURCES})
    target_include_directories(graw_campaign_recomp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${GRAWSP_GEN})
    target_link_libraries(graw_campaign_recomp PRIVATE rex::runtime)
    rexglue_apply_target_settings(graw_campaign_recomp)
    rexglue_apply_recomp_settings(graw_campaign_recomp "${GRAWSP_GEN}/grawsp_pch.h")
    add_dependencies(graw_campaign_recomp grawsp_codegen)
    add_dependencies(graw_campaign grawsp_codegen)
    target_include_directories(graw_campaign PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${GRAWSP_GEN})
    target_link_libraries(graw_campaign PRIVATE graw_campaign_recomp rex::runtime)
    rexglue_configure_target(graw_campaign GPU_PLUGINS xenos)
    target_include_directories(graw_campaign PRIVATE ${GRAW_XXHASH_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/thirdparty/stb)
endif()

# --- graw_mp.exe: multiplayer (GR3Xenon_Release.exe) ---
set(GRAWMP_GEN "${CMAKE_CURRENT_SOURCE_DIR}/mp/generated/default")
if(EXISTS "${GRAWMP_GEN}/sources.cmake")
    include("${GRAWMP_GEN}/sources.cmake")
    set(GRAWMP_GENERATED_SOURCES ${GENERATED_SOURCES})
    set_source_files_properties(${GRAWMP_GENERATED_SOURCES}
        PROPERTIES COMPILE_OPTIONS "${REXGLUE_RECOMP_OPTIONS}")

    add_custom_command(
        OUTPUT "${GRAWMP_GEN}/codegen.build.stamp" ${GRAWMP_GENERATED_SOURCES}
        COMMAND $<TARGET_FILE:rex::rexglue> codegen ${CMAKE_CURRENT_SOURCE_DIR}/mp/grawmp_manifest.toml
        DEPFILE "${GRAWMP_GEN}/codegen.d"
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/mp
        COMMENT "Generating recompiled code for multiplayer (grawmp)"
        VERBATIM)
    add_custom_target(grawmp_codegen DEPENDS "${GRAWMP_GEN}/codegen.build.stamp")

    if(WIN32)
        add_executable(graw_mp WIN32 src/main_mp.cpp src/graw_cvars.cpp src/graw_mp_hooks.cpp src/graw_shader_prep.cpp src/graw_launcher.cpp src/graw_icon.cpp src/graw_install.cpp src/graw_pc_menu.cpp src/graw_settings.cpp src/graw_perf_overlay.cpp src/graw_menu_mouse.cpp src/graw_debug_tools.cpp)
    else()
        add_executable(graw_mp src/main_mp.cpp src/graw_cvars.cpp src/graw_mp_hooks.cpp src/graw_shader_prep.cpp src/graw_launcher.cpp src/graw_icon.cpp src/graw_install.cpp src/graw_pc_menu.cpp src/graw_settings.cpp src/graw_perf_overlay.cpp src/graw_menu_mouse.cpp src/graw_debug_tools.cpp)
    endif()
    target_compile_definitions(graw_mp PRIVATE GRAW_PC_MENU_MP=1)
    add_library(graw_mp_recomp OBJECT ${GRAWMP_GENERATED_SOURCES})
    target_include_directories(graw_mp_recomp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${GRAWMP_GEN})
    target_link_libraries(graw_mp_recomp PRIVATE rex::runtime)
    rexglue_apply_target_settings(graw_mp_recomp)
    rexglue_apply_recomp_settings(graw_mp_recomp "${GRAWMP_GEN}/grawmp_pch.h")
    add_dependencies(graw_mp_recomp grawmp_codegen)
    add_dependencies(graw_mp grawmp_codegen)
    target_include_directories(graw_mp PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${GRAWMP_GEN})
    target_link_libraries(graw_mp PRIVATE graw_mp_recomp rex::runtime)
    rexglue_configure_target(graw_mp GPU_PLUGINS xenos)
    target_include_directories(graw_mp PRIVATE ${GRAW_XXHASH_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/thirdparty/stb)
endif()
