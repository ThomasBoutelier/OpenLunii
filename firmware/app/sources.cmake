# SPDX-License-Identifier: GPL-3.0-only
# Sources de la logique applicative, partagées entre build hôte et cible.
set(OL_APP_DIR ${CMAKE_CURRENT_LIST_DIR})
set(OL_APP_SOURCES
  ${OL_APP_DIR}/core/ol_common.c
  ${OL_APP_DIR}/core/ol_crc32.c
  ${OL_APP_DIR}/net/ol_http.c
  ${OL_APP_DIR}/net/ol_abs.c
  ${OL_APP_DIR}/net/ol_abs_json.c
  ${OL_APP_DIR}/net/ol_abs_queue.c
  ${OL_APP_DIR}/input/ol_input.c
  ${OL_APP_DIR}/hw/ol_tone.c
  ${OL_APP_DIR}/hw/ol_amp_seq.c
  ${OL_APP_DIR}/hw/ol_ili9341_seq.c
  ${OL_APP_DIR}/hw/ol_sd_proto.c
  ${OL_APP_DIR}/library/ol_book.c
  ${OL_APP_DIR}/library/ol_metadata.c
  ${OL_APP_DIR}/library/ol_library.c
  ${OL_APP_DIR}/progress/ol_progress.c
  ${OL_APP_DIR}/player/ol_player.c
  ${OL_APP_DIR}/ui/ol_ui.c
  ${OL_APP_DIR}/audio/ol_pcm.c
  ${OL_APP_DIR}/audio/ol_mp3.c
  ${OL_APP_DIR}/gfx/ol_gfx.c
  ${OL_APP_DIR}/gfx/ol_bmp.c
  ${OL_APP_DIR}/gfx/ol_render.c
  ${OL_APP_DIR}/sys/ol_sys.c
  ${OL_APP_DIR}/apps/audiobooks/ol_audiobooks.c
  ${OL_APP_DIR}/apps/settings/ol_settings.c
  ${OL_APP_DIR}/ol_app.c
)
