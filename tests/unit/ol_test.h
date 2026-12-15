/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Mini-framework de tests (aucune dépendance). Chaque fichier test_*.c est
 * un exécutable enregistré dans CTest.
 *
 *   OL_TEST(nom) { OL_CHECK(cond); OL_CHECK_EQ_INT(a, b); ... }
 *   int main(void) { return OL_RUN(nom1, nom2, ...); }
 */
#ifndef OL_TEST_H
#define OL_TEST_H

#include <stdio.h>
#include <string.h>

static int ol_test_failures;
static const char *ol_test_current;

#define OL_TEST(name) static void name(void)

#define OL_FAIL_(fmt, ...)                                                               \
    do {                                                                                 \
        ol_test_failures++;                                                              \
        fprintf(stderr, "  ÉCHEC %s (%s:%d) : " fmt "\n", ol_test_current, __FILE__,      \
                __LINE__, __VA_ARGS__);                                                  \
    } while (0)

#define OL_CHECK(cond)                                  \
    do {                                                \
        if (!(cond)) OL_FAIL_("%s", #cond);             \
    } while (0)

#define OL_CHECK_EQ_INT(a, b)                                                          \
    do {                                                                               \
        long long ol_a_ = (long long)(a), ol_b_ = (long long)(b);                      \
        if (ol_a_ != ol_b_) OL_FAIL_("%s == %s (%lld != %lld)", #a, #b, ol_a_, ol_b_); \
    } while (0)

#define OL_CHECK_EQ_STR(a, b)                                                      \
    do {                                                                           \
        const char *ol_a_ = (a), *ol_b_ = (b);                                     \
        if (strcmp(ol_a_, ol_b_) != 0) OL_FAIL_("%s == \"%s\" (obtenu \"%s\")", #a, \
                                                ol_b_, ol_a_);                     \
    } while (0)

typedef void (*ol_test_fn)(void);

static int ol_test_run(const char *names, ol_test_fn *fns, int n)
{
    char buf[4096];
    snprintf(buf, sizeof buf, "%s", names);
    char *save = NULL;
    char *tok = strtok_r(buf, ", ", &save);
    for (int i = 0; i < n; i++) {
        ol_test_current = tok ? tok : "?";
        int before = ol_test_failures;
        fns[i]();
        printf("%s %s\n", ol_test_failures == before ? "[ OK ]" : "[ÉCHEC]", ol_test_current);
        tok = strtok_r(NULL, ", ", &save);
    }
    printf("%d test(s), %d échec(s)\n", n, ol_test_failures);
    return ol_test_failures == 0 ? 0 : 1;
}

#define OL_RUN(...)                                                                  \
    ol_test_run(#__VA_ARGS__, (ol_test_fn[]){__VA_ARGS__},                           \
                (int)(sizeof((ol_test_fn[]){__VA_ARGS__}) / sizeof(ol_test_fn)))

#endif
