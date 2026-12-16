# SPDX-License-Identifier: GPL-3.0-only
# OpenLunii — build hôte (tests et simulateur).
# Le firmware ARM est un projet CMake séparé : firmware/CMakeLists.txt
# (voir le Makefile racine : `make test`, `make firmware`).
cmake_minimum_required(VERSION 3.20)
project(openlunii_host C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# C11 strict + POSIX.1-2008 (strnlen, strtok_r, dirent) : portable macOS/Linux.
add_compile_definitions(_POSIX_C_SOURCE=200809L)

option(OL_SANITIZE "Compiler les tests avec ASan/UBSan" ON)

set(OL_WARNINGS -Wall -Wextra -Wshadow -Wstrict-prototypes -Wpointer-arith
                -Wcast-qual -Wundef -Wformat=2 -Werror)

if(OL_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

set(TP ${CMAKE_CURRENT_SOURCE_DIR}/firmware/third_party)

# --- Logique applicative indépendante du matériel ---------------------------
include(firmware/app/sources.cmake)
add_library(openlunii_app STATIC ${OL_APP_SOURCES})
target_include_directories(openlunii_app PUBLIC
  firmware/app firmware/hal ${TP}/jsmn ${TP}/minimp3)
target_compile_options(openlunii_app PRIVATE ${OL_WARNINGS})
# minimp3 est inclus dans ol_mp3.c : on ne lui impose pas nos warnings stricts.
set_source_files_properties(firmware/app/audio/ol_mp3.c PROPERTIES COMPILE_OPTIONS "-Wno-cast-qual;-Wno-shadow;-Wno-undef")
target_link_libraries(openlunii_app PUBLIC m)

# --- Ports desktop (tests, simulateur) -------------------------------------
add_library(openlunii_host_ports STATIC simulator/ports/host_ports.c simulator/ports/fake_net.c)
target_include_directories(openlunii_host_ports PUBLIC simulator/ports)
target_link_libraries(openlunii_host_ports PUBLIC openlunii_app)
target_compile_options(openlunii_host_ports PRIVATE ${OL_WARNINGS})

# --- Tests -------------------------------------------------------------------
enable_testing()
set(OL_FIXTURES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
foreach(t sys audiobooks settings http abs core input library progress player ui mp3 gfx render hw sd_proto)
  add_executable(test_${t} tests/unit/test_${t}.c)
  target_link_libraries(test_${t} PRIVATE openlunii_host_ports)
  target_include_directories(test_${t} PRIVATE tests/unit)
  target_compile_definitions(test_${t} PRIVATE OL_FIXTURES_DIR="${OL_FIXTURES_DIR}")
  target_compile_options(test_${t} PRIVATE ${OL_WARNINGS})
  add_test(NAME unit_${t} COMMAND test_${t})
endforeach()

# Lunii V3 hardware profile selection (portable board logic, ADR 0014).
add_executable(test_v3_profile tests/unit/test_v3_profile.c firmware/boards/lunii-v3/ol_v3_profile.c)
target_link_libraries(test_v3_profile PRIVATE openlunii_app)
target_include_directories(test_v3_profile PRIVATE tests/unit firmware/boards/lunii-v3)
target_compile_options(test_v3_profile PRIVATE ${OL_WARNINGS})
add_test(NAME unit_v3_profile COMMAND test_v3_profile)

add_executable(test_app tests/integration/test_app.c)
target_link_libraries(test_app PRIVATE openlunii_host_ports)
target_compile_definitions(test_app PRIVATE OL_FIXTURES_DIR="${OL_FIXTURES_DIR}")
target_compile_options(test_app PRIVATE ${OL_WARNINGS})
add_test(NAME integration_app COMMAND test_app)

# Tests Python des outils (si python3 est disponible).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME tools_register_guard
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/scripts/test_register_guard.py)
  add_test(NAME tools_memory_budget
           COMMAND ${Python3_EXECUTABLE} -m unittest discover -s scripts -p "test_*.py"
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  foreach(tool audiobook-converter bench diagnostics boot_model)
    add_test(NAME tools_${tool}
             COMMAND ${Python3_EXECUTABLE} -m unittest discover -s tools/${tool} -p "test_*.py"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  endforeach()
  # Le test de bout en bout de l'import utilise le simulateur s'il est compilé.
  set_tests_properties(tools_audiobook-converter PROPERTIES DEPENDS integration_app)
endif()

# --- Simulateur en terminal --------------------------------------------------
add_executable(openlunii_sim simulator/sim_main.c)
target_link_libraries(openlunii_sim PRIVATE openlunii_host_ports)
target_compile_options(openlunii_sim PRIVATE ${OL_WARNINGS})

# Audiobookshelf integration driver (real client code over a POSIX TCP transport);
# exercised by `make test-abs` against a Docker server, not by `make test`.
add_executable(openlunii_abs_it simulator/abs_it_main.c simulator/ports/posix_net.c)
target_link_libraries(openlunii_abs_it PRIVATE openlunii_host_ports)
target_compile_options(openlunii_abs_it PRIVATE ${OL_WARNINGS})

add_executable(openlunii_render simulator/render_main.c)
target_link_libraries(openlunii_render PRIVATE openlunii_host_ports)
target_compile_options(openlunii_render PRIVATE ${OL_WARNINGS})

find_package(SDL2 QUIET CONFIG)
if(NOT TARGET SDL2::SDL2)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
    if(TARGET PkgConfig::SDL2)
      add_library(SDL2::SDL2 ALIAS PkgConfig::SDL2)
    endif()
  endif()
endif()
if(TARGET SDL2::SDL2)
  add_library(openlunii_sdl_audio STATIC simulator/ports/sdl_audio.c)
  target_link_libraries(openlunii_sdl_audio PUBLIC openlunii_app SDL2::SDL2)
  target_include_directories(openlunii_sdl_audio PUBLIC simulator/ports)
  target_compile_options(openlunii_sdl_audio PRIVATE ${OL_WARNINGS})
  add_executable(test_sdl_audio tests/unit/test_sdl_audio.c)
  target_link_libraries(test_sdl_audio PRIVATE openlunii_sdl_audio)
  target_compile_definitions(test_sdl_audio PRIVATE OL_FIXTURES_DIR="${OL_FIXTURES_DIR}")
  target_compile_options(test_sdl_audio PRIVATE ${OL_WARNINGS})
  add_test(NAME unit_sdl_audio COMMAND test_sdl_audio)
  set_tests_properties(unit_sdl_audio PROPERTIES ENVIRONMENT "SDL_AUDIODRIVER=dummy")
  add_executable(openlunii_sim_gui simulator/gui/sim_gui.c)
  target_link_libraries(openlunii_sim_gui PRIVATE openlunii_host_ports openlunii_sdl_audio)
  target_compile_options(openlunii_sim_gui PRIVATE ${OL_WARNINGS})
  file(COPY ${OL_FIXTURES_DIR}/sdcard DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/gui-test)
  add_test(NAME smoke_sim_gui COMMAND ${CMAKE_COMMAND}
           -DOL_GUI=$<TARGET_FILE:openlunii_sim_gui> -DOL_RENDER=$<TARGET_FILE:openlunii_render>
           -DOL_DIR=${CMAKE_CURRENT_BINARY_DIR}/gui-test
           -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/smoke_gui.cmake)
  set_tests_properties(smoke_sim_gui PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endif()
