cmake_minimum_required(VERSION 3.22)
set(UR_VERSION "0.1.0" CACHE STRING "Project version (major.minor.patch)")
project(RoyalGameOfUr VERSION ${UR_VERSION} LANGUAGES CXX)

include(GNUInstallDirs)
include(CTest)
option(UR_BUILD_APP "Build the Qt Quick 3D application" ON)
option(UR_BUILD_PACKAGES "Enable platform release packages with CPack" OFF)

add_library(ur_core STATIC
    src/core/board.cpp
    src/core/rules.cpp
    src/core/replay.cpp
)
target_include_directories(ur_core PUBLIC src/core)
target_compile_features(ur_core PUBLIC cxx_std_20)

set(ai_data "${CMAKE_CURRENT_BINARY_DIR}/ur_ai_data.inc")
add_custom_command(
    OUTPUT "${ai_data}"
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/assets/ai"
            "-DOUTPUT=${ai_data}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedAI.cmake"
    DEPENDS cmake/EmbedAI.cmake assets/ai/finkel.end assets/ai/finkel.net
            assets/ai/masters.end assets/ai/masters.net
    VERBATIM
)
add_library(ur_ai STATIC
    src/ai/ai.cpp
    src/ai/model.cpp
    "${ai_data}"
)
target_include_directories(ur_ai PUBLIC src/ai PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(ur_ai PUBLIC ur_core)
target_compile_features(ur_ai PUBLIC cxx_std_20)

if(BUILD_TESTING)
    add_executable(score_test tests/score_test.cpp src/audio/score.cpp)
    target_include_directories(score_test PRIVATE src/audio)
    target_link_libraries(score_test PRIVATE ur_core)
    add_test(NAME score COMMAND score_test)

    add_executable(board_test tests/board_test.cpp)
    target_link_libraries(board_test PRIVATE ur_core)
    add_test(NAME board COMMAND board_test)

    add_executable(rules_test tests/rules_test.cpp)
    target_link_libraries(rules_test PRIVATE ur_core)
    add_test(NAME rules COMMAND rules_test)

    add_executable(ai_test tests/ai_test.cpp)
    target_link_libraries(ai_test PRIVATE ur_ai)
    add_test(NAME ai COMMAND ai_test)

    add_executable(endgame_test tests/endgame_test.cpp)
    target_link_libraries(endgame_test PRIVATE ur_ai)
    add_test(NAME endgame COMMAND endgame_test)

    find_package(Python3 3.10 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME packaging COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tests/packaging_test.py")
    endif()
endif()

if(NOT UR_BUILD_APP)
    return()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Quick3D Multimedia)
qt_standard_project_setup(REQUIRES 6.8)
qt_add_executable(royal-game-of-ur WIN32 src/main.cpp src/capture.cpp)
option(UR_INTEL_PROFILE "Enable the offscreen Intel Vulkan profiling command" OFF)
if(UR_INTEL_PROFILE)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
    target_sources(royal-game-of-ur PRIVATE tools/profile_intel.cpp)
    target_link_libraries(royal-game-of-ur PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(royal-game-of-ur PRIVATE UR_INTEL_PROFILE)
endif()
set(music_dir "${CMAKE_CURRENT_SOURCE_DIR}/assets/music")
set(music_files courtyard.wav opening.wav crossing.wav homeward.wav victory.wav)
list(TRANSFORM music_files PREPEND "${music_dir}/")
qt_add_resources(royal-game-of-ur music PREFIX "/music" BASE "${music_dir}" FILES ${music_files})
set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/Capture.qml PROPERTIES QT_RESOURCE_ALIAS Capture.qml)
set_source_files_properties(qml/EnvironmentPresets.js PROPERTIES QT_RESOURCE_ALIAS EnvironmentPresets.js)
set_source_files_properties(qml/CameraSpring.qml PROPERTIES QT_RESOURCE_ALIAS CameraSpring.qml)
set_source_files_properties(qml/BoardScene.qml PROPERTIES QT_RESOURCE_ALIAS BoardScene.qml)
set_source_files_properties(qml/MesopotamiaBackdrop.qml PROPERTIES QT_RESOURCE_ALIAS MesopotamiaBackdrop.qml)
set_source_files_properties(qml/HudOverlay.qml PROPERTIES QT_RESOURCE_ALIAS HudOverlay.qml)
set_source_files_properties(qml/TitleOverlay.qml PROPERTIES QT_RESOURCE_ALIAS TitleOverlay.qml)
set_source_files_properties(qml/RulesModal.qml PROPERTIES QT_RESOURCE_ALIAS RulesModal.qml)

qt_add_qml_module(royal-game-of-ur
    URI RoyalGameOfUr
    DEPENDENCIES QtQuick3D
    SOURCES
        src/geometry.cpp
        src/geometry.h
        src/audio/score.cpp
        src/audio/sound_engine.cpp
        src/audio/sound_engine.h
        src/presentation/counter_motion.cpp
        src/presentation/dice_physics.cpp
        src/presentation/counter_motion.h
        src/presentation/dice_physics.h
        src/presentation/match_controller.cpp
        src/presentation/match_controller.h
    QML_FILES
        qml/Main.qml
        qml/Capture.qml
        qml/EnvironmentPresets.js
        qml/BoardScene.qml
        qml/CameraSpring.qml
        qml/MesopotamiaBackdrop.qml
        qml/HudOverlay.qml
        qml/TitleOverlay.qml
        qml/RulesModal.qml
)
target_include_directories(royal-game-of-ur PRIVATE src src/audio src/presentation)

# Only exported GLBs are needed on the build host. Blender stays on the artist's machine.
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(model_dir "${CMAKE_CURRENT_BINARY_DIR}/models")
set(mesh_names Board Die Counter SkyDome Table Plinth Mat Cup DateBowl Jar Cloth
               Lamp Flame ShellBlanks RawLapis Burin BowDrill)
list(TRANSFORM mesh_names PREPEND "assets/models/" OUTPUT_VARIABLE mesh_sources)
list(TRANSFORM mesh_sources APPEND ".glb")
list(TRANSFORM mesh_names APPEND ".bin" OUTPUT_VARIABLE model_files)
list(APPEND model_files BoardLite.bin Oiledtimber.png Rivershell.png Lapis.png
                Redlimestone.png Paletips.png Darkstone.png)
list(TRANSFORM model_files PREPEND "${model_dir}/")
add_custom_command(
    OUTPUT ${model_files}
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/pack_models.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/models" "${model_dir}"
    DEPENDS tools/pack_models.py ${mesh_sources}
    VERBATIM
)
qt_add_resources(royal-game-of-ur models PREFIX "/models" BASE "${model_dir}" FILES ${model_files})

qt_add_resources(royal-game-of-ur probes PREFIX "/probes" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/probes"
    FILES
        assets/probes/courtyard.hdr
        assets/probes/river_terrace.hdr
        assets/probes/dusk.hdr
        assets/probes/lamplit.hdr
        assets/probes/museum.hdr
)

set(texture_files
    assets/textures/Backdrop_courtyard.jpg
    assets/textures/Backdrop_river_terrace.jpg
    assets/textures/Backdrop_dusk.jpg
    assets/textures/Backdrop_lamplit.jpg
    assets/textures/BoardLite_albedo.png
    assets/textures/BoardLite_worn.png
    assets/textures/BoardLite_normal.png
    assets/textures/BoardLite_roughness.png
    assets/textures/Clay.png
    assets/textures/Clay_normal.png
    assets/textures/Endgrain.png
    assets/textures/Flame.png
    assets/textures/Studio.png
    assets/textures/Linen.png
    assets/textures/Darkstone_normal.png
    assets/textures/Darkstone_roughness.png
    assets/textures/DieGlow.png
    assets/textures/MoveCapture.png
    assets/textures/MoveDot.png
    assets/textures/MoveExit.png
    assets/textures/MovePool.png
    assets/textures/MoveRing.png
    assets/textures/MoveRosette.png
    assets/textures/Lapis_normal.png
    assets/textures/Lapis_roughness.png
    assets/textures/Lapis_worn.png
    assets/textures/Oiledtimber_normal.png
    assets/textures/Oiledtimber_roughness.png
    assets/textures/Oiledtimber_worn.png
    assets/textures/Paletips_normal.png
    assets/textures/Paletips_roughness.png
    assets/textures/Redlimestone_normal.png
    assets/textures/Redlimestone_roughness.png
    assets/textures/Redlimestone_worn.png
    assets/textures/Rivershell_normal.png
    assets/textures/Rivershell_roughness.png
    assets/textures/Rivershell_worn.png
    assets/textures/Table_albedo.png
    assets/textures/Table_height.png
    assets/textures/Table_normal.png
    assets/textures/Table_roughness.png
)
qt_add_resources(royal-game-of-ur textures PREFIX "/textures" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures" FILES ${texture_files})
qt_add_resources(royal-game-of-ur icons PREFIX "/icons" BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons" FILES assets/icons/royal-game-of-ur.png)
target_link_libraries(royal-game-of-ur PRIVATE ur_core ur_ai Qt6::Quick Qt6::Quick3D Qt6::Multimedia)

if(BUILD_TESTING)
    add_executable(controller_test
        tests/controller_test.cpp
        src/audio/score.cpp
        src/audio/sound_engine.cpp
        src/presentation/counter_motion.cpp
        src/presentation/dice_physics.cpp
        src/presentation/match_controller.cpp
    )
    target_include_directories(controller_test PRIVATE src/audio src/presentation)
    target_link_libraries(controller_test PRIVATE ur_core ur_ai Qt6::Gui Qt6::Qml Qt6::Multimedia)
    add_test(NAME controller COMMAND controller_test)
    set_tests_properties(controller PROPERTIES ENVIRONMENT "UR_NO_AUDIO=1")

    add_executable(geometry_test
        tests/geometry_test.cpp
        src/geometry.cpp
    )
    target_include_directories(geometry_test PRIVATE src)
    target_link_libraries(geometry_test PRIVATE Qt6::Quick3D)
    add_test(NAME geometry COMMAND geometry_test)

    find_package(Qt6QuickTest QUIET)
    if(TARGET Qt6::QuickTest AND TARGET Qt6::qmltestrunner)
        add_test(NAME camera COMMAND Qt6::qmltestrunner -platform offscreen
                 -input "${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_camera.qml")
    endif()
endif()

install(TARGETS royal-game-of-ur RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(WIN32)
    install(FILES LICENSE THIRD_PARTY_LICENSES.md README.md DESTINATION .)
    install(FILES LICENSES/GPL-3.0-only.txt DESTINATION LICENSES)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION "${CMAKE_INSTALL_BINDIR}")
    include(InstallRequiredSystemLibraries)
    qt_generate_deploy_qml_app_script(
        TARGET royal-game-of-ur
        OUTPUT_SCRIPT deploy_script
        NO_COMPILER_RUNTIME
    )
    install(SCRIPT ${deploy_script})
    if(UR_BUILD_PACKAGES)
        include(cmake/Packaging.cmake)
    endif()
    return()
endif()

install(FILES packaging/royal-game-of-ur.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/royal-game-of-ur.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES assets/icons/royal-game-of-ur.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
install(FILES LICENSE THIRD_PARTY_LICENSES.md LICENSES/GPL-3.0-only.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/royal-game-of-ur)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/royal-game-of-ur RENAME copyright)
install(FILES THIRD_PARTY_LICENSES.md README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/royal-game-of-ur)

if(UR_BUILD_PACKAGES)
    if(NOT CMAKE_INSTALL_PREFIX STREQUAL "/usr")
        message(FATAL_ERROR "Release packages require -DCMAKE_INSTALL_PREFIX=/usr")
    endif()
    # System packages link against system Qt libraries; avoid unnecessary $ORIGIN RPATHs.
    set_target_properties(royal-game-of-ur PROPERTIES INSTALL_RPATH "")
    include(cmake/Packaging.cmake)
endif()
