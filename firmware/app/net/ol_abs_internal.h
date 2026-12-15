/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_ABS_INTERNAL_H
#define OL_ABS_INTERNAL_H
#include "ol_abs.h"
bool ol_abs_id_valid(const char *);
bool ol_abs_key_valid(const char *);
ol_status_t ol_abs_json_feed(ol_abs_t *, const uint8_t *, size_t);
ol_status_t ol_abs_json_finish(ol_abs_t *);
#endif
