/* SPDX-License-Identifier: GPL-3.0-only */
#include "host_ports.h"
#include "library/ol_library.h"
#include "library/ol_metadata.h"
#include "ol_test.h"

#ifndef OL_FIXTURES_DIR
#error "OL_FIXTURES_DIR doit être défini par CMake"
#endif

static ol_book_t book;
static ol_library_t lib;
static ol_library_scratch_t scratch;

static int parse(const char *json) { return ol_metadata_parse(json, strlen(json), &book); }

OL_TEST(metadata_minimal_valid)
{
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b1\","
                          "\"title\":\"T\",\"chapters\":[{\"file\":\"001.mp3\",\"duration_ms\":5}]}"),
                    OL_OK);
    OL_CHECK_EQ_STR(book.id, "b1");
    OL_CHECK_EQ_INT(book.chapter_count, 1);
    OL_CHECK_EQ_STR(book.chapters[0].title, "");
    OL_CHECK_EQ_INT(book.duration_ms, 5);
}

OL_TEST(metadata_rejects_bad_documents)
{
    /* format, version, id, chapitres, types et chemins invalides */
    OL_CHECK_EQ_INT(parse("[]"), OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"x\",\"version\":1,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[{\"file\":\"a\",\"duration_ms\":1}]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":2,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[{\"file\":\"a\",\"duration_ms\":1}]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"B/../x\","
                          "\"title\":\"T\",\"chapters\":[{\"file\":\"a\",\"duration_ms\":1}]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[{\"file\":\"../x.mp3\",\"duration_ms\":1}]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[{\"file\":\"a\",\"duration_ms\":-1}]}"),
                    OL_ERR_FORMAT);
    OL_CHECK_EQ_INT(parse("{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b\",\"title\":\"T\","
                          "\"chapters\":[{\"file\":\"a\",\"duration_ms\":1.5}]}"),
                    OL_ERR_FORMAT);
}

OL_TEST(metadata_too_many_chapters)
{
    static char json[64 * 1024];
    size_t n = (size_t)snprintf(json, sizeof json,
                                "{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"big\","
                                "\"title\":\"T\",\"chapters\":[");
    for (int i = 0; i <= OL_MAX_CHAPTERS; i++) {
        n += (size_t)snprintf(json + n, sizeof json - n, "%s{\"file\":\"%03d.mp3\",\"duration_ms\":1}",
                              i ? "," : "", i + 1);
    }
    snprintf(json + n, sizeof json - n, "]}");
    int r = parse(json);
    OL_CHECK(r == OL_ERR_FULL);
}

OL_TEST(metadata_truncates_long_strings_safely)
{
    char json[512];
    char title[200];
    memset(title, 'a', sizeof title - 1);
    title[sizeof title - 1] = '\0';
    snprintf(json, sizeof json,
             "{\"format\":\"openlunii-book\",\"version\":1,\"id\":\"b\",\"title\":\"%s\","
             "\"chapters\":[{\"file\":\"a\",\"duration_ms\":1}]}",
             title);
    OL_CHECK_EQ_INT(parse(json), OL_OK);
    OL_CHECK_EQ_INT(strlen(book.title), OL_TITLE_MAX - 1);
}

OL_TEST(library_scan_fixture)
{
    host_fs_t hfs;
    ol_fs_port_t fs = host_fs_port(&hfs, OL_FIXTURES_DIR "/sdcard");
    OL_CHECK_EQ_INT(ol_library_scan(&lib, &fs, &scratch), OL_OK);
    OL_CHECK_EQ_INT(lib.count, 2);
    OL_CHECK_EQ_INT(lib.rejected, 2); /* broken + mismatch */
    /* Tri par titre. */
    OL_CHECK_EQ_STR(lib.books[0].id, "alice-merveilles");
    OL_CHECK_EQ_STR(lib.books[1].id, "petit-prince");
    OL_CHECK_EQ_INT(lib.books[1].chapter_count, 3);
    OL_CHECK_EQ_INT(lib.books[1].duration_ms, 180000); /* recalculée, pas 999 */
    OL_CHECK_EQ_INT(ol_library_find(&lib, "petit-prince"), 1);
    OL_CHECK_EQ_INT(ol_library_find(&lib, "absent"), -1);
}

OL_TEST(library_load_book_details)
{
    host_fs_t hfs;
    ol_fs_port_t fs = host_fs_port(&hfs, OL_FIXTURES_DIR "/sdcard");
    OL_CHECK_EQ_INT(ol_library_load_book(&fs, "petit-prince", &scratch, &book), OL_OK);
    OL_CHECK_EQ_STR(book.author, "Antoine de Saint-Exupéry"); /* échappement é */
    OL_CHECK_EQ_STR(book.chapters[0].title, "Chapitre 1 — L'éléphant");
    OL_CHECK_EQ_STR(book.chapters[2].title, "Épilogue \xF0\x9F\x8C\xB9"); /* paire UTF-16 */
    OL_CHECK_EQ_INT(book.chapters[1].start_ms, 60000);
    OL_CHECK_EQ_INT(book.chapters[2].start_ms, 150000);
    OL_CHECK_EQ_STR(book.abs_item_id, "");
    OL_CHECK_EQ_INT(ol_library_load_book(&fs, "alice-merveilles", &scratch, &book), OL_OK);
    OL_CHECK_EQ_STR(book.abs_item_id, "li_8f2c");
    OL_CHECK_EQ_INT(ol_library_load_book(&fs, "absent", &scratch, &book), OL_ERR_NOT_FOUND);
    OL_CHECK_EQ_INT(ol_library_load_book(&fs, "../etc", &scratch, &book), OL_ERR_ARG);
}

OL_TEST(library_missing_root_is_empty)
{
    host_fs_t hfs;
    ol_fs_port_t fs = host_fs_port(&hfs, OL_FIXTURES_DIR "/inexistant");
    OL_CHECK_EQ_INT(ol_library_scan(&lib, &fs, &scratch), OL_OK);
    OL_CHECK_EQ_INT(lib.count, 0);
}

OL_TEST(book_locate)
{
    host_fs_t hfs;
    ol_fs_port_t fs = host_fs_port(&hfs, OL_FIXTURES_DIR "/sdcard");
    ol_library_load_book(&fs, "petit-prince", &scratch, &book);
    uint16_t ch;
    uint32_t off;
    ol_book_locate(&book, 0, &ch, &off);
    OL_CHECK(ch == 0 && off == 0);
    ol_book_locate(&book, 60000, &ch, &off);
    OL_CHECK(ch == 1 && off == 0);
    ol_book_locate(&book, 175000, &ch, &off);
    OL_CHECK(ch == 2 && off == 25000);
    ol_book_locate(&book, 999999, &ch, &off);
    OL_CHECK(ch == 2 && off == 30000);
}

OL_TEST(path_building)
{
    char p[32];
    OL_CHECK_EQ_INT(ol_library_path(p, sizeof p, "abc", "001.mp3"), OL_OK);
    OL_CHECK_EQ_STR(p, "/audiobooks/abc/001.mp3");
    OL_CHECK_EQ_INT(ol_library_path(p, 10, "abc", "001.mp3"), OL_ERR_FULL);
}

int main(void)
{
    return OL_RUN(metadata_minimal_valid, metadata_rejects_bad_documents,
                  metadata_too_many_chapters, metadata_truncates_long_strings_safely,
                  library_scan_fixture, library_load_book_details, library_missing_root_is_empty,
                  book_locate, path_building);
}
