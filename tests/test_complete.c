/**
 * @file test_complete.c
 * @brief complete.c を PC で確認する (make test)
 */
#include <stdio.h>
#include <string.h>
#include "complete.h"

static int total, failed;

static void check(const char *what, int ok)
{
    total++;
    if (!ok) {
        failed++;
        printf("NG: %s\n", what);
    }
}

static struct complete c;

static void run(const char *prefix, const char *const *names)
{
    complete_start(&c, prefix, (int)strlen(prefix));
    for (; *names; names++)
        complete_add(&c, *names);
}

int main(void)
{
    static const char *const names[] = { "adb", "adblisten", "adbscan", "beep", "wav", "wavmem",
                                         "a_name_longer_than_the_limit_of_31_characters", 0 };
    run("be", names);
    check("one match", c.count == 1 && !strcmp(c.common, "beep"));
    run("adbs", names);
    check("one of several", c.count == 1 && !strcmp(c.common, "adbscan"));
    run("ad", names);
    check("common part", c.count == 3 && !strcmp(c.common, "adb"));
    run("wav", names);
    check("no progress", c.count == 2 && !strcmp(c.common, "wav"));
    run("zz", names);
    check("no match", c.count == 0 && !c.common[0]);
    run("wavmemx", names);
    check("longer than the name", c.count == 0);
    run("a_", names);
    check("long name is cut", c.count == 1 && strlen(c.common) == COMPLETE_MAX);

    check("start of line", complete_word("be", 2) == 0);
    check("argument", complete_word("help be", 7) == 5);
    check("after operator", complete_word("x=tic", 5) == 2);
    check("cursor inside", complete_word("help beep", 6) == 5);
    check("empty", complete_word("", 0) == -1);
    check("after space", complete_word("help ", 5) == -1);
    check("number", complete_word("d 0x80", 6) == -1);
    check("in string", complete_word("ls \"So", 6) == -1);
    check("after string", complete_word("f \"a\\\"b\", ti", 12) == 10);
    printf("complete: %d checks, %d failed\n", total, failed);
    return failed != 0;
}
