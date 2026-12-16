# SPDX-License-Identifier: GPL-3.0-only
# OpenLunii — firmware build for the Lunii V3 (STM32F730), RAM images only (ADR 0013, 0014).
#   cmake -S firmware -B build/firmware -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
# (le Makefile racine le fait : `make firmware`)
cmake_minimum_required(VERSION 3.20)
project(openlunii_firmware C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # attributs GCC dans les en-têtes CMSIS

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE MinSizeRel)
endif()
set(CMAKE_C_FLAGS_MINSIZEREL "-Os -g3")

get_filename_component(OL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
set(OL_WARNINGS -Wall -Wextra -Wshadow -Wpointer-arith -Wundef -Wformat=2 -Werror)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# --- Bibliothèque applicative compilée pour la cible (contrôle de taille) ----
include(${CMAKE_CURRENT_SOURCE_DIR}/app/sources.cmake)
add_library(openlunii_app_target STATIC ${OL_APP_SOURCES})
target_include_directories(openlunii_app_target PUBLIC app hal ${TP}/jsmn ${TP}/minimp3)
target_compile_options(openlunii_app_target PRIVATE ${OL_WARNINGS})
set_source_files_properties(app/audio/ol_mp3.c PROPERTIES COMPILE_OPTIONS "-Wno-shadow;-Wno-undef")

# --- BSP STM32F7 ------------------------------------------------------------
add_library(ol_bsp_stm32f7 OBJECT
  bsp/stm32f7/bsp.c
  bsp/stm32f7/syscalls.c
  ${TP}/cmsis_device_f7/Source/startup_stm32f730xx.s)
target_include_directories(ol_bsp_stm32f7 PUBLIC
  bsp/stm32f7 ${TP}/cmsis_device_f7/Include ${TP}/cmsis_core/Include)
target_compile_definitions(ol_bsp_stm32f7 PUBLIC STM32F730xx)
target_compile_options(ol_bsp_stm32f7 PRIVATE $<$<COMPILE_LANGUAGE:C>:${OL_WARNINGS}>)

# --- Lunii V3 board -----------------------------------------------------------
# Explicit hardware profile (ADR 0014): the straps only CHECK this choice.
# "none" (default) builds every image but drives nothing revision-dependent:
# the amplifier diagnostics refuse to run until a profile is chosen.
set(OL_V3_PROFILES none v3-pam8019-mcp73833 v3-pam8019-bq25170 v3-max9792-mcp73833 v3-max9792-bq25170)
set(OL_V3_PROFILE "none" CACHE STRING "Lunii V3 hardware profile (firmware/boards/lunii-v3/ol_v3_profile.c)")
set_property(CACHE OL_V3_PROFILE PROPERTY STRINGS ${OL_V3_PROFILES})
if(NOT OL_V3_PROFILE IN_LIST OL_V3_PROFILES)
  message(FATAL_ERROR "OL_V3_PROFILE='${OL_V3_PROFILE}' is not one of: ${OL_V3_PROFILES}")
endif()
set(OL_BOARD_DIR boards/lunii-v3)
add_library(ol_board_lunii_v3 OBJECT ${OL_BOARD_DIR}/ol_v3_profile.c ${OL_BOARD_DIR}/board_profile.c)
target_include_directories(ol_board_lunii_v3 PUBLIC ${OL_BOARD_DIR} app)
target_compile_definitions(ol_board_lunii_v3 PRIVATE OL_V3_PROFILE="${OL_V3_PROFILE}")
target_link_libraries(ol_board_lunii_v3 PUBLIC ol_bsp_stm32f7)
target_compile_options(ol_board_lunii_v3 PRIVATE ${OL_WARNINGS})

# Every V3 image runs from RAM, loaded over SWD: nothing is ever written to
# flash. The post-build guard refuses any loadable section outside SRAM.
set(OL_RAM_RANGE "0x20000000-0x20040000")
function(ol_ram_image target)
  set_target_properties(${target} PROPERTIES SUFFIX ".elf")
  target_link_libraries(${target} PRIVATE ol_bsp_stm32f7)
  if(NOT ARGV1 STREQUAL "BSP_ONLY")
    target_link_libraries(${target} PRIVATE ol_board_lunii_v3)
  endif()
  target_compile_options(${target} PRIVATE ${OL_WARNINGS})
  target_link_options(${target} PRIVATE
    -T${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32f730_ram.ld -Wl,-Map=${target}.map)
  set_target_properties(${target} PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32f730_ram.ld)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_elf_regions.py
            --readelf ${CMAKE_READELF} $<TARGET_FILE:${target}> ${OL_RAM_RANGE}
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${target}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${target}>
    VERBATIM)
endfunction()

# --- Minimal validation program (BSP only, no profile, no app code) -----------
# UART4 or debugger-visible counter. Neither build drives the backlight.
function(ol_hello_image target mode)
  add_executable(${target} ${OL_BOARD_DIR}/hello_main.c)
  if(mode STREQUAL "watch")
    target_compile_definitions(${target} PRIVATE OL_HELLO_WATCH)
  endif()
  ol_ram_image(${target} BSP_ONLY)
  set(checker ${OL_ROOT}/scripts/check_hello.py)
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${checker})
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${Python3_EXECUTABLE} -I ${checker} ${CMAKE_READELF}
            $<TARGET_FILE:${target}> ${target}.bin ${mode}
    VERBATIM)
endfunction()
ol_hello_image(lunii-v3-hello-ram uart)
ol_hello_image(lunii-v3-hello-watch-ram watch)

# --- Bring-up (identification + passive GPIO explorer) -------------------------
add_executable(lunii-v3-bringup-ram ${OL_BOARD_DIR}/bringup_main.c app/input/ol_input.c)
target_link_options(lunii-v3-bringup-ram PRIVATE -Wl,--print-memory-usage)
ol_ram_image(lunii-v3-bringup-ram)

# Rapport de taille de la logique applicative sur cible.
add_custom_target(app-size ALL
  COMMAND ${CMAKE_SIZE} -t $<TARGET_FILE:openlunii_app_target>
  DEPENDS openlunii_app_target VERBATIM)

# Measure all portable modules, including APIs that the stub main never calls,
# in the only layout a V3 can run today: everything (code included) in SRAM.
set(OL_SIZECHECK lunii-v3-app-sizecheck)
set(OL_LAYOUT ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32f730_ram_app.ld)
set(OL_BUDGET ${CMAKE_CURRENT_SOURCE_DIR}/budget/lunii-v3-ram.json)
add_executable(${OL_SIZECHECK} ${OL_BOARD_DIR}/sizecheck_main.c)
set_target_properties(${OL_SIZECHECK} PROPERTIES SUFFIX ".elf" LINK_DEPENDS
  "${OL_LAYOUT};${OL_BUDGET};${OL_ROOT}/scripts/check_memory_budget.py;${OL_ROOT}/scripts/stack_report.py")
target_link_libraries(${OL_SIZECHECK} PRIVATE ol_bsp_stm32f7
  -Wl,--whole-archive openlunii_app_target -Wl,--no-whole-archive)
target_compile_options(${OL_SIZECHECK} PRIVATE ${OL_WARNINGS})
foreach(target openlunii_app_target ol_bsp_stm32f7 ${OL_SIZECHECK})
  target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C>:-fstack-usage>)
  if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND CMAKE_C_COMPILER_VERSION VERSION_GREATER_EQUAL 12)
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C>:-fcallgraph-info=su>)
  endif()
endforeach()
target_link_options(${OL_SIZECHECK} PRIVATE -T${OL_LAYOUT} -Wl,-Map=${OL_SIZECHECK}.map)
add_custom_command(TARGET ${OL_SIZECHECK} POST_BUILD
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_elf_regions.py
          --readelf ${CMAKE_READELF} $<TARGET_FILE:${OL_SIZECHECK}> ${OL_RAM_RANGE}
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_memory_budget.py
          --readelf ${CMAKE_READELF} $<TARGET_FILE:${OL_SIZECHECK}> ${OL_SIZECHECK}.map ${OL_BUDGET}
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/stack_report.py
          --budget ${OL_BUDGET} --output ${OL_SIZECHECK}-stack.txt
          CMakeFiles/openlunii_app_target.dir CMakeFiles/ol_bsp_stm32f7.dir CMakeFiles/${OL_SIZECHECK}.dir
  BYPRODUCTS ${OL_SIZECHECK}.map ${OL_SIZECHECK}-stack.txt
  VERBATIM)

# --- Independent V3 diagnostic firmwares (RAM only, never flashed) -----------
# Each one tests one subsystem and prints PASS/FAIL/WAIT-USER on UART4.
# Drivers are compiled only: not validated on hardware (docs/hardware/lunii-v3/compatibility.md).
function(ol_diag name)
  set(target lunii-v3-diag-${name}-ram)
  add_executable(${target} ${ARGN} app/core/ol_common.c)
  target_include_directories(${target} PRIVATE drivers/stm32f7 app hal ${TP}/font8x8)
  ol_ram_image(${target})
endfunction()

ol_diag(input ${OL_BOARD_DIR}/diag/main_input.c app/input/ol_input.c)
ol_diag(audio ${OL_BOARD_DIR}/diag/main_audio.c drivers/stm32f7/ol_audio_dac.c
        drivers/stm32f7/ol_amp.c drivers/stm32f7/ol_clock.c app/hw/ol_tone.c app/hw/ol_amp_seq.c)
ol_diag(lcd ${OL_BOARD_DIR}/diag/main_lcd.c drivers/stm32f7/ol_lcd_ili9341.c
        drivers/stm32f7/ol_clock.c app/hw/ol_ili9341_seq.c app/gfx/ol_gfx.c)

# SD card (read-only FatFs) and MP3 playback diagnostics.
set(OL_FATFS_SOURCES drivers/stm32f7/ol_sdmmc.c drivers/fatfs/diskio.c app/hw/ol_sd_proto.c
    ${TP}/fatfs/ff.c ${TP}/fatfs/ffunicode.c)
ol_diag(sd ${OL_BOARD_DIR}/diag/main_sd.c drivers/stm32f7/ol_clock.c app/core/ol_crc32.c ${OL_FATFS_SOURCES})
ol_diag(mp3 ${OL_BOARD_DIR}/diag/main_mp3.c drivers/stm32f7/ol_clock.c drivers/stm32f7/ol_audio_dac.c
        drivers/stm32f7/ol_amp.c app/hw/ol_amp_seq.c app/audio/ol_mp3.c ${OL_FATFS_SOURCES})
foreach(d sd mp3)
  target_include_directories(lunii-v3-diag-${d}-ram PRIVATE drivers/fatfs ${TP}/fatfs ${TP}/minimp3)
endforeach()
# Third-party code: keep upstream sources untouched, relax only the warnings they trigger.
set_source_files_properties(${TP}/fatfs/ff.c ${TP}/fatfs/ffunicode.c TARGET_DIRECTORY
    lunii-v3-diag-sd-ram lunii-v3-diag-mp3-ram PROPERTIES COMPILE_OPTIONS "-Wno-error")
