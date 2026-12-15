# SPDX-License-Identifier: GPL-3.0-only
# Vérifie jusqu'aux pixels de la texture, après la copie des douze bandes.
execute_process(COMMAND "${OL_GUI}" "${OL_DIR}/sdcard" --frames 2 --screenshot "${OL_DIR}/screen.ppm"
                COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${OL_RENDER}" "${OL_DIR}/sdcard" library "${OL_DIR}/reference.ppm"
                COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OL_DIR}/screen.ppm" "${OL_DIR}/reference.ppm"
                COMMAND_ERROR_IS_FATAL ANY)
