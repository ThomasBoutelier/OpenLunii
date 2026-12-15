# SPDX-License-Identifier: GPL-3.0-only
# Fichier de toolchain CMake : ARM GNU Toolchain (arm-none-eabi), Cortex-M7.
# Cherche d'abord la toolchain locale installée par scripts/setup-toolchain.sh.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

get_filename_component(_ol_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
find_program(ARM_GCC arm-none-eabi-gcc
  HINTS "${_ol_root}/.toolchain/arm-gnu-toolchain/bin" REQUIRED)
get_filename_component(_tc_bin "${ARM_GCC}" DIRECTORY)

set(CMAKE_C_COMPILER   "${_tc_bin}/arm-none-eabi-gcc")
set(CMAKE_ASM_COMPILER "${_tc_bin}/arm-none-eabi-gcc")
set(CMAKE_OBJCOPY      "${_tc_bin}/arm-none-eabi-objcopy" CACHE FILEPATH "")
set(CMAKE_SIZE         "${_tc_bin}/arm-none-eabi-size" CACHE FILEPATH "")
set(CMAKE_READELF      "${_tc_bin}/arm-none-eabi-readelf" CACHE FILEPATH "")

# STM32F730 : Cortex-M7 avec FPU simple précision.
set(OL_CPU_FLAGS "-mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard")
set(CMAKE_C_FLAGS_INIT   "${OL_CPU_FLAGS} -ffunction-sections -fdata-sections -fno-common")
set(CMAKE_ASM_FLAGS_INIT "${OL_CPU_FLAGS} -x assembler-with-cpp")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${OL_CPU_FLAGS} -Wl,--gc-sections -specs=nano.specs -Wl,--no-warn-rwx-segments")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
