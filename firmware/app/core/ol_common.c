/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_common.h"

size_t ol_strlcpy(char *dst, const char *src, size_t dst_size)
{
    size_t i = 0;
    if (dst_size == 0) {
        return 0;
    }
    if (src != NULL) {
        while (i + 1 < dst_size && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
    return i;
}
