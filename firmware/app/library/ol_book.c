/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_book.h"

bool ol_book_id_valid(const char *id)
{
    size_t n = 0;
    if (id == NULL) return false;
    for (; id[n] != '\0'; n++) {
        char c = id[n];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok || n >= OL_BOOK_ID_MAX) return false;
    }
    return n > 0;
}

void ol_book_locate(const ol_book_t *book, uint32_t abs_ms, uint16_t *chapter, uint32_t *offset_ms)
{
    *chapter = 0;
    *offset_ms = 0;
    if (book == NULL || book->chapter_count == 0) return;
    for (uint16_t c = 0; c < book->chapter_count; c++) {
        const ol_chapter_t *ch = &book->chapters[c];
        if (abs_ms < ch->start_ms + ch->duration_ms || c + 1 == book->chapter_count) {
            *chapter = c;
            uint32_t off = abs_ms - ch->start_ms;
            *offset_ms = off > ch->duration_ms ? ch->duration_ms : off;
            return;
        }
    }
}
