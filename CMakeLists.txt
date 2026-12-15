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
add_library(openlunii_host_ports STATIC simulator/ports/host_ports.c)
target_include_directories(openlunii_host_ports PUBLIC simulator/ports)
target_link_libraries(openlunii_host_ports PUBLIC openlunii_app)
target_compile_options(openlunii_host_ports PRIVATE ${OL_WARNINGS})

# --- Tests -------------------------------------------------------------------
enable_testing()
set(OL_FIXTURES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
foreach(t core input library progress player ui mp3)
  add_executable(test_${t} tests/unit/test_${t}.c)
  target_link_libraries(test_${t} PRIVATE openlunii_host_ports)
  target_include_directories(test_${t} PRIVATE tests/unit)
  target_compile_definitions(test_${t} PRIVATE OL_FIXTURES_DIR="${OL_FIXTURES_DIR}")
  target_compile_options(test_${t} PRIVATE ${OL_WARNINGS})
  add_test(NAME unit_${t} COMMAND test_${t})
endforeach()

add_executable(test_app tests/integration/test_app.c)
target_link_libraries(test_app PRIVATE openlunii_host_ports)
target_compile_definitions(test_app PRIVATE OL_FIXTURES_DIR="${OL_FIXTURES_DIR}")
target_compile_options(test_app PRIVATE ${OL_WARNINGS})
add_test(NAME integration_app COMMAND test_app)

# Tests Python des outils (si python3 est disponible).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  foreach(tool audiobook-converter firmware-flash)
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
