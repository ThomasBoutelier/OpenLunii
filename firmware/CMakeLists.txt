# SPDX-License-Identifier: GPL-3.0-only
# OpenLunii — build cible STM32F730 (Lunii V2 pour commencer).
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

# --- Firmware de bring-up V2 ------------------------------------------------
# Deux variantes du même code :
#   *-ram  : chargée en RAM par SWD (aucune écriture flash) — VOIE RECOMMANDÉE
#   *-qspi : image fa.bin pour la QSPI — EXPÉRIMENTALE, ne pas installer
#            avant validation de l'algorithme CRC (voir tools/firmware-flash)
function(ol_firmware name linker_script allowed_ranges)
  add_executable(${name} boards/lunii-v2/bringup_main.c app/input/ol_input.c)
  set_target_properties(${name} PROPERTIES SUFFIX ".elf")
  target_include_directories(${name} PRIVATE boards/lunii-v2 app)
  target_link_libraries(${name} PRIVATE ol_bsp_stm32f7)
  target_compile_options(${name} PRIVATE ${OL_WARNINGS})
  target_link_options(${name} PRIVATE
    -T${CMAKE_CURRENT_SOURCE_DIR}/linker/${linker_script}
    -Wl,-Map=${name}.map -Wl,--print-memory-usage)
  set_target_properties(${name} PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/linker/${linker_script})
  add_custom_command(TARGET ${name} POST_BUILD
    # Garde-fou : refuse toute section chargeable hors des plages autorisées.
    COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_elf_regions.py
            --readelf ${CMAKE_READELF} $<TARGET_FILE:${name}> ${allowed_ranges}
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${name}> ${name}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${name}>
    VERBATIM)
endfunction()

ol_firmware(lunii-v2-bringup-ram stm32f730_ram.ld "0x20000000-0x20040000")
ol_firmware(lunii-v2-bringup-qspi stm32f730_qspi_v2.ld "0x90000000-0x90040000")

# Rapport de taille de la logique applicative sur cible.
add_custom_target(app-size ALL
  COMMAND ${CMAKE_SIZE} -t $<TARGET_FILE:openlunii_app_target>
  DEPENDS openlunii_app_target VERBATIM)

# Measure all portable modules, including APIs that the stub main never calls.
set(OL_SIZECHECK lunii-v2-app-sizecheck)
# ADR 0012 dual-boot layout (136 KiB of QSPI): reported by default, enforced on demand.
option(OL_ENFORCE_DUALBOOT_BUDGET "Fail the build if the app exceeds the 136 KiB dual-boot budget" OFF)
if(OL_ENFORCE_DUALBOOT_BUDGET)
  set(OL_DUALBOOT_FLAG "")
else()
  set(OL_DUALBOOT_FLAG "--report-only")
endif()
set(OL_LAYOUT ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32f730_qspi_v2_app.ld)
set(OL_BUDGET ${CMAKE_CURRENT_SOURCE_DIR}/budget/lunii-v2.json)
add_executable(${OL_SIZECHECK} boards/lunii-v2/sizecheck_main.c)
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
          --readelf ${CMAKE_READELF} $<TARGET_FILE:${OL_SIZECHECK}> 0x90000000-0x90040000
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_memory_budget.py
          --readelf ${CMAKE_READELF} $<TARGET_FILE:${OL_SIZECHECK}> ${OL_SIZECHECK}.map ${OL_BUDGET}
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_memory_budget.py ${OL_DUALBOOT_FLAG}
          --readelf ${CMAKE_READELF} $<TARGET_FILE:${OL_SIZECHECK}> ${OL_SIZECHECK}.map
          ${CMAKE_CURRENT_SOURCE_DIR}/budget/lunii-v2-dualboot.json
  COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/stack_report.py
          --budget ${OL_BUDGET} --output ${OL_SIZECHECK}-stack.txt
          CMakeFiles/openlunii_app_target.dir CMakeFiles/ol_bsp_stm32f7.dir CMakeFiles/${OL_SIZECHECK}.dir
  BYPRODUCTS ${OL_SIZECHECK}.map ${OL_SIZECHECK}-stack.txt
  VERBATIM)

# --- Independent V2 diagnostic firmwares (RAM only, never flashed) -----------
# Each one tests one subsystem and prints PASS/FAIL/WAIT-USER on UART4.
# Drivers are compiled only: not validated on hardware (docs/hardware/lunii-v2/drivers.md).
function(ol_diag name)
  set(target lunii-v2-diag-${name}-ram)
  add_executable(${target} ${ARGN} app/core/ol_common.c)
  set_target_properties(${target} PROPERTIES SUFFIX ".elf")
  target_include_directories(${target} PRIVATE boards/lunii-v2 drivers/stm32f7 app hal ${TP}/font8x8)
  target_link_libraries(${target} PRIVATE ol_bsp_stm32f7)
  target_compile_options(${target} PRIVATE ${OL_WARNINGS})
  target_link_options(${target} PRIVATE
    -T${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32f730_ram.ld -Wl,-Map=${target}.map)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${Python3_EXECUTABLE} -I ${OL_ROOT}/scripts/check_elf_regions.py
            --readelf ${CMAKE_READELF} $<TARGET_FILE:${target}> 0x20000000-0x20040000
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${target}>
    VERBATIM)
endfunction()

ol_diag(input boards/lunii-v2/diag/main_input.c app/input/ol_input.c)
ol_diag(audio boards/lunii-v2/diag/main_audio.c drivers/stm32f7/ol_audio_dac.c
        drivers/stm32f7/ol_amp.c drivers/stm32f7/ol_clock.c app/hw/ol_tone.c app/hw/ol_amp_seq.c)
ol_diag(lcd boards/lunii-v2/diag/main_lcd.c drivers/stm32f7/ol_lcd_ili9341.c
        drivers/stm32f7/ol_clock.c app/hw/ol_ili9341_seq.c app/gfx/ol_gfx.c)

# SD card (read-only FatFs) and MP3 playback diagnostics.
set(OL_FATFS_SOURCES drivers/stm32f7/ol_sdmmc.c drivers/fatfs/diskio.c app/hw/ol_sd_proto.c
    ${TP}/fatfs/ff.c ${TP}/fatfs/ffunicode.c)
ol_diag(sd boards/lunii-v2/diag/main_sd.c drivers/stm32f7/ol_clock.c app/core/ol_crc32.c ${OL_FATFS_SOURCES})
ol_diag(mp3 boards/lunii-v2/diag/main_mp3.c drivers/stm32f7/ol_clock.c drivers/stm32f7/ol_audio_dac.c
        drivers/stm32f7/ol_amp.c app/hw/ol_amp_seq.c app/audio/ol_mp3.c ${OL_FATFS_SOURCES})
foreach(d sd mp3)
  target_include_directories(lunii-v2-diag-${d}-ram PRIVATE drivers/fatfs ${TP}/fatfs ${TP}/minimp3)
endforeach()
# Third-party code: keep upstream sources untouched, relax only the warnings they trigger.
set_source_files_properties(${TP}/fatfs/ff.c ${TP}/fatfs/ffunicode.c TARGET_DIRECTORY
    lunii-v2-diag-sd-ram lunii-v2-diag-mp3-ram PROPERTIES COMPILE_OPTIONS "-Wno-error")
