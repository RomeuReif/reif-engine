cmake_minimum_required(VERSION 3.24)
project(engine_survival VERSION 1.15.0 LANGUAGES C CXX)

include(FetchContent)
include(CTest)

option(ENGINE_VIDEO "Build the SDL3 window and software capture" ON)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(engine_runtime STATIC src/runtime.cpp)
target_compile_features(engine_runtime PUBLIC cxx_std_20)
target_link_libraries(engine_runtime PUBLIC nlohmann_json::nlohmann_json)

add_executable(engine src/main.cpp)
target_link_libraries(engine PRIVATE engine_runtime)

if(ENGINE_VIDEO)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        URL https://www.libsdl.org/release/SDL3-3.2.28.tar.gz
        URL_HASH SHA256=1330671214d146f8aeb1ed399fc3e081873cdb38b5189d1f8bb6ab15bbc04211
    )
    FetchContent_MakeAvailable(SDL3)
    target_sources(engine PRIVATE src/video.cpp)
    target_compile_definitions(engine PRIVATE ENGINE_WITH_VIDEO)
    target_link_libraries(engine PRIVATE SDL3::SDL3-static)
endif()

if(BUILD_TESTING)
    set(scene "${CMAKE_CURRENT_SOURCE_DIR}/samples/movement/scene.json")
    set(replay "${CMAKE_CURRENT_SOURCE_DIR}/samples/movement/replay.json")
    add_test(NAME validate_scene COMMAND engine validate "${scene}")
    add_test(NAME inspect_scene COMMAND engine inspect "${scene}")
    set_tests_properties(inspect_scene PROPERTIES PASS_REGULAR_EXPRESSION "wall.center")
    add_test(NAME replay_120_ticks COMMAND engine replay "${scene}" "${replay}")
    add_test(NAME replay_repeat COMMAND engine replay "${scene}" "${replay}")
    add_test(NAME reject_duplicate_entity
        COMMAND "${CMAKE_COMMAND}"
            "-DENGINE=$<TARGET_FILE:engine>"
            "-DSCENE=${CMAKE_CURRENT_SOURCE_DIR}/tests/duplicate.json"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/reject.cmake"
    )
    if(ENGINE_VIDEO)
        add_test(NAME render_replay
            COMMAND engine replay "${scene}" "${replay}" --frame "${CMAKE_CURRENT_BINARY_DIR}/movement.bmp"
        )
    endif()
endif()

add_executable(survival src/survival/main.cpp src/survival/project.cpp src/survival/session.cpp)
target_include_directories(survival PRIVATE src)
target_link_libraries(survival PRIVATE engine_runtime)
if(ENGINE_VIDEO)
    target_sources(survival PRIVATE src/survival/view.cpp)
    target_compile_definitions(survival PRIVATE ENGINE_WITH_VIDEO)
    target_link_libraries(survival PRIVATE SDL3::SDL3-static)
endif()

if(BUILD_TESTING)
    set(survival_sample "${CMAKE_CURRENT_SOURCE_DIR}/samples/survival")
    foreach(case base danger consumables)
        add_test(NAME survival_${case}
            COMMAND survival replay "${survival_sample}/scene.json" "${survival_sample}/replay-${case}.json")
    endforeach()
    if(ENGINE_VIDEO)
        add_test(NAME survival_first_person_capture
            COMMAND survival frame "${survival_sample}/scene.json" "${CMAKE_CURRENT_BINARY_DIR}/valley.bmp")
    endif()
endif()
install(TARGETS engine survival RUNTIME DESTINATION .)
install(DIRECTORY samples DESTINATION .)
if(BUILD_TESTING)
    add_test(NAME survival_edit_and_play
        COMMAND "${CMAKE_COMMAND}"
            "-DPROGRAM=$<TARGET_FILE:survival>"
            "-DSAMPLE=${survival_sample}"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/survival-patch-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/survival_patch.cmake"
    )
endif()

add_executable(studio src/studio/main.cpp src/studio/project.cpp src/studio/geometry.cpp src/studio/playtest.cpp)
target_compile_features(studio PRIVATE cxx_std_20)
target_link_libraries(studio PRIVATE nlohmann_json::nlohmann_json)
if(ENGINE_VIDEO)
    target_sources(studio PRIVATE src/studio/render.cpp src/studio/editor.cpp)
    target_compile_definitions(studio PRIVATE ENGINE_WITH_VIDEO)
    target_link_libraries(studio PRIVATE SDL3::SDL3-static)
endif()
if(BUILD_TESTING)
    set(studio_sample "${CMAKE_CURRENT_SOURCE_DIR}/samples/studio")
    add_test(NAME studio_validate COMMAND studio validate "${studio_sample}/scene.json")
    add_test(NAME studio_authoring
        COMMAND "${CMAKE_COMMAND}" "-DSTUDIO=$<TARGET_FILE:studio>"
                "-DSAMPLE=${studio_sample}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/studio-authoring"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/studio.cmake")
    if(ENGINE_VIDEO)
        add_test(NAME studio_capture COMMAND studio capture "${studio_sample}/scene.json"
                 "${CMAKE_CURRENT_BINARY_DIR}/studio-weights.bmp" weights 0.32)
    endif()
endif()
install(TARGETS studio RUNTIME DESTINATION .)

if(BUILD_TESTING)
    add_test(NAME studio_valley_collision_and_rig
        COMMAND "${CMAKE_COMMAND}" "-DSTUDIO=$<TARGET_FILE:studio>"
                "-DSCENE=${CMAKE_CURRENT_SOURCE_DIR}/samples/valley/scene.json"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/valley-probe"
                "-DVIDEO=${ENGINE_VIDEO}" "-DFRAME=${CMAKE_CURRENT_BINARY_DIR}/valley-crouch.bmp"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/valley.cmake")
endif()

if(BUILD_TESTING)
    add_test(NAME studio_outpost_mission
        COMMAND "${CMAKE_COMMAND}" "-DSTUDIO=$<TARGET_FILE:studio>"
                "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/samples/outpost"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/outpost-proof" "-DVIDEO=${ENGINE_VIDEO}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/outpost.cmake")
endif()

# Jolt is pinned and compiled without CPU features above the x86-64 baseline.
option(ENGINE_PHYSICS "Build the ECS and Jolt runtime" ON)
if(ENGINE_PHYSICS)
    set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
    set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
    set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
    set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
    set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
    foreach(extension AVX AVX2 AVX512 SSE4_1 SSE4_2 LZCNT TZCNT F16C FMADD)
        set(USE_${extension} OFF CACHE BOOL "" FORCE)
    endforeach()
    FetchContent_Declare(JoltPhysics
        URL https://codeload.github.com/jrouwe/JoltPhysics/tar.gz/refs/tags/v5.3.0
        URL_HASH SHA256=e7f9621e480646c434150e1fbe3a9410f4ec4b04ffe54791e0678326b741b918
        SOURCE_SUBDIR Build)
    FetchContent_MakeAvailable(JoltPhysics)
endif()
if(ENGINE_PHYSICS)
    add_library(reif_world STATIC src/world/project.cpp src/world/physics.cpp src/world/features.cpp
        src/world/replay.cpp src/world/animation.cpp src/world/environment.cpp src/world/multiplayer.cpp)
    target_compile_features(reif_world PUBLIC cxx_std_20)
    target_link_libraries(reif_world PUBLIC Jolt nlohmann_json::nlohmann_json)
    add_executable(world src/world/main.cpp)
    target_link_libraries(world PRIVATE reif_world)
    install(TARGETS world RUNTIME DESTINATION .)
endif()

option(ENGINE_GPU "Build the OpenGL renderer for the ECS world" ON)
if(ENGINE_PHYSICS AND ENGINE_VIDEO)
    target_sources(reif_world PRIVATE src/world/graphics.cpp src/studio/render.cpp
        src/studio/editor.cpp)
    target_compile_definitions(reif_world PUBLIC ENGINE_WITH_VIDEO)
    target_link_libraries(reif_world PUBLIC SDL3::SDL3-static)
    if(ENGINE_GPU)
        target_sources(reif_world PRIVATE src/world/gpu.cpp)
        target_compile_definitions(reif_world PUBLIC ENGINE_GPU PRIVATE REIF_WORLD_VERSION="${PROJECT_VERSION}")
    endif()
endif()
if(ENGINE_PHYSICS AND BUILD_TESTING)
    add_test(NAME world_ecs_jolt_replay_and_cli
        COMMAND "${CMAKE_COMMAND}" "-DWORLD=$<TARGET_FILE:world>"
               "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/samples/physics"
               "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/world-test"
               -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/world.cmake")
endif()

option(ENGINE_GPU_SMOKE_TEST "Run OpenGL render tests with SDL offscreen and EGL" OFF)
if(ENGINE_GPU_SMOKE_TEST AND ENGINE_GPU AND ENGINE_PHYSICS AND ENGINE_VIDEO AND BUILD_TESTING)
    add_test(NAME world_gpu_culling_and_cpu_fallback
        COMMAND "${CMAKE_COMMAND}" "-DWORLD=$<TARGET_FILE:world>"
            "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/samples/physics"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/world-gpu-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/world_render.cmake")
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING)
    add_test(NAME world_expedition_streaming_animation_and_ik
        COMMAND "${CMAKE_COMMAND}" "-DWORLD=$<TARGET_FILE:world>"
            "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/samples/expedition"
            "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/expedition-test"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expedition.cmake")
    if(ENGINE_GPU_SMOKE_TEST AND ENGINE_GPU AND ENGINE_VIDEO)
        add_test(NAME world_expedition_csm_clock_and_vfx
            COMMAND "${CMAKE_COMMAND}" "-DWORLD=$<TARGET_FILE:world>"
                "-DSAMPLE=${CMAKE_CURRENT_SOURCE_DIR}/samples/expedition"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/expedition-gpu-test" -DGPU=ON
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expedition.cmake")
    endif()
endif()

add_library(reif_net STATIC src/network/transport.cpp src/network/level.cpp src/world/cells.cpp
    src/studio/project.cpp src/studio/geometry.cpp src/studio/playtest.cpp)
target_compile_features(reif_net PUBLIC cxx_std_20)
target_link_libraries(reif_net PUBLIC nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(reif_net PRIVATE ws2_32)
endif()
add_executable(reifnet src/network/server.cpp src/network/survival_loop.cpp src/network/quest.cpp src/network/studio_gameplay.cpp)
target_link_libraries(reifnet PRIVATE reif_net)
if(ENGINE_PHYSICS)
    target_link_libraries(reif_world PUBLIC reif_net)
endif()
install(TARGETS reifnet RUNTIME DESTINATION .)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME network_two_clients_persistence_economy
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/network.py" "$<TARGET_FILE:reifnet>")
    endif()
endif()

add_executable(reifmcp src/mcp/main.cpp src/survival/project.cpp src/survival/session.cpp)
target_include_directories(reifmcp PRIVATE src)
target_compile_definitions(reifmcp PRIVATE REIF_ENGINE_VERSION="${PROJECT_VERSION}")
target_link_libraries(reifmcp PRIVATE engine_runtime)
if(ENGINE_PHYSICS)
    target_link_libraries(reifmcp PRIVATE reif_world)
    target_compile_definitions(reifmcp PRIVATE ENGINE_WITH_STUDIO)
endif()
if(ENGINE_VIDEO)
    target_sources(reifmcp PRIVATE src/survival/view.cpp)
    target_compile_definitions(reifmcp PRIVATE ENGINE_WITH_VIDEO)
    target_link_libraries(reifmcp PRIVATE SDL3::SDL3-static)
endif()
install(TARGETS reifmcp RUNTIME DESTINATION .)
if(BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME mcp_transaction_gate_replay
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp.py" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/survival" "${CMAKE_CURRENT_BINARY_DIR}/mcp-evidence" "${ENGINE_VIDEO}")
    set_tests_properties(mcp_transaction_gate_replay PROPERTIES TIMEOUT 30)
endif()

if(BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME studio_asset_pipeline_prefabs_and_hierarchy
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/phase10.py" "$<TARGET_FILE:studio>"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/assets.py" "${CMAKE_CURRENT_SOURCE_DIR}/samples/outpost"
            "${CMAKE_CURRENT_BINARY_DIR}/phase10-studio" "${ENGINE_VIDEO}")
    set_tests_properties(studio_asset_pipeline_prefabs_and_hierarchy PROPERTIES TIMEOUT 60)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING)
    set(feature_world "${CMAKE_CURRENT_SOURCE_DIR}/samples/expedition/expedition.world.json")
    set(feature_replay "${CMAKE_CURRENT_SOURCE_DIR}/samples/expedition/features.replay.json")
    add_test(NAME runtime_face_ragdoll_cloth_water_profile
        COMMAND world profile "${feature_world}" "${feature_replay}")
    if(ENGINE_GPU_SMOKE_TEST AND ENGINE_GPU AND ENGINE_VIDEO)
        add_test(NAME runtime_effects_opengl_timing_and_capture
            COMMAND world render "${feature_world}" "${CMAKE_CURRENT_BINARY_DIR}/features-gpu.bmp"
                gpu "${feature_replay}" features)
        set_tests_properties(runtime_effects_opengl_timing_and_capture PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
            PASS_REGULAR_EXPRESSION "\"gpuElapsedMs\"[ \t]*:[ \t]*[0-9]")
    endif()
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    set(multiplayer_backend none)
    if(ENGINE_VIDEO)
        set(multiplayer_backend cpu)
    endif()
    if(ENGINE_VIDEO AND ENGINE_GPU AND ENGINE_GPU_SMOKE_TEST)
        set(multiplayer_backend gpu)
    endif()
    add_test(NAME world_multiplayer_two_clients_loot_and_base
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/multiplayer.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/outpost.world.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/outpost.replay.json"
            "${CMAKE_CURRENT_BINARY_DIR}/multiplayer-evidence" "${multiplayer_backend}")
    set_tests_properties(world_multiplayer_two_clients_loot_and_base PROPERTIES TIMEOUT 70)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME mcp_studio_cabin_collision_and_streaming
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_studio.py"
            "$<TARGET_FILE:reifmcp>" "${CMAKE_CURRENT_SOURCE_DIR}/samples"
            "${CMAKE_CURRENT_BINARY_DIR}/mcp-studio-evidence" "${ENGINE_VIDEO}")
    set_tests_properties(mcp_studio_cabin_collision_and_streaming PROPERTIES TIMEOUT 45)
endif()


if(ENGINE_GPU_SMOKE_TEST AND ENGINE_GPU AND ENGINE_VIDEO AND ENGINE_PHYSICS AND BUILD_TESTING)
    add_test(NAME world_opengl_benchmark_smoke
        COMMAND world benchmark "${CMAKE_CURRENT_SOURCE_DIR}/samples/expedition/expedition.world.json" 12 3)
    set_tests_properties(world_opengl_benchmark_smoke PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen"
        PASS_REGULAR_EXPRESSION "acceptance60Fps.*false")
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME world_survival_two_agents_and_mcp_restart
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/survival_mission.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/survival.world.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/survival.mission.json"
            "${CMAKE_CURRENT_BINARY_DIR}/survival-mission-evidence" "${multiplayer_backend}")
    set_tests_properties(world_survival_two_agents_and_mcp_restart PROPERTIES TIMEOUT 55)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME mcp_studio_inventory_conditions_and_collision
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/studio_rules.py"
            "$<TARGET_FILE:reifmcp>" "$<TARGET_FILE:studio>" "${CMAKE_CURRENT_SOURCE_DIR}/samples/outpost"
            "${CMAKE_CURRENT_BINARY_DIR}/studio-rules-evidence" "${ENGINE_VIDEO}")
    set_tests_properties(mcp_studio_inventory_conditions_and_collision PROPERTIES TIMEOUT 40)
    add_test(NAME mcp_studio_repair_with_negative_controls
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/studio_repair.py"
            "$<TARGET_FILE:reifmcp>" "${CMAKE_CURRENT_SOURCE_DIR}/samples/outpost"
            "${CMAKE_CURRENT_BINARY_DIR}/studio-repair-evidence" "${ENGINE_VIDEO}")
    set_tests_properties(mcp_studio_repair_with_negative_controls PROPERTIES TIMEOUT 40)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME mcp_studio_npc_patrol_and_timed_drops
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/studio_events.py"
            "$<TARGET_FILE:reifmcp>" "$<TARGET_FILE:studio>" "${CMAKE_CURRENT_SOURCE_DIR}/samples/outpost"
            "${CMAKE_CURRENT_BINARY_DIR}/studio-events-evidence" "${ENGINE_VIDEO}")
    set_tests_properties(mcp_studio_npc_patrol_and_timed_drops PROPERTIES TIMEOUT 40)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME world_network_quest_key_gate_and_restart
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/network_quest.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/quest.world.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/quest.replay.json"
            "${CMAKE_CURRENT_BINARY_DIR}/network-quest-evidence" "${multiplayer_backend}")
    set_tests_properties(world_network_quest_key_gate_and_restart PROPERTIES TIMEOUT 55)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME world_survival_quest_death_respawn_and_restart
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/network_survival_quest.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/survival-quest.world.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples/network/survival-quest.replay.json"
            "${CMAKE_CURRENT_BINARY_DIR}/survival-quest-evidence" "${multiplayer_backend}")
    set_tests_properties(world_survival_quest_death_respawn_and_restart PROPERTIES TIMEOUT 55)
endif()

if(ENGINE_PHYSICS AND BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME world_studio_rules_multiplayer_and_restart
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/network_studio_gameplay.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples"
            "${CMAKE_CURRENT_BINARY_DIR}/studio-network-evidence" "${multiplayer_backend}")
    set_tests_properties(world_studio_rules_multiplayer_and_restart PROPERTIES TIMEOUT 50)
    add_test(NAME world_streamed_multiplayer_loot_and_base_restart
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/streaming_multiplayer.py"
            "$<TARGET_FILE:reifnet>" "$<TARGET_FILE:world>" "$<TARGET_FILE:reifmcp>"
            "${CMAKE_CURRENT_SOURCE_DIR}/samples"
            "${CMAKE_CURRENT_BINARY_DIR}/streaming-network-evidence" "${multiplayer_backend}")
    set_tests_properties(world_streamed_multiplayer_loot_and_base_restart PROPERTIES TIMEOUT 65)
endif()
