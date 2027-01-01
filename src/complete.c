/**
 * @file complete.c
 * @brief 名前の補完 (complete.h)。機種にも画面にも依存しないので、PC でテストできる
 */
#include "complete.h"

static int is_name(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

void complete_start(struct complete *c, const char *prefix, int len)
{
    c->prefix = prefix;
    c->len = len;
    c->count = 0;
    c->common[0] = 0;
}

int complete_add(struct complete *c, const char *name)
{
    for (int i = 0; i < c->len; i++)
        if (name[i] != c->prefix[i])
            return 0;
    int n = 0;
    if (c->count++ == 0) {
        for (; n < COMPLETE_MAX && name[n]; n++)
            c->common[n] = name[n];
    } else {
        while (c->common[n] && c->common[n] == name[n])
            n++;
    }
    c->common[n] = 0;
    return 1;
}

int complete_word(const char *line, int pos)
{
    int quoted = 0;
    for (int i = 0; i < pos; i++) {
        if (quoted && line[i] == '\\')
            i++;
        else if (line[i] == '"')
            quoted = !quoted;
    }
    int start = pos;
    while (start > 0 && is_name(line[start - 1]))
        start--;
    if (quoted || start == pos || (line[start] >= '0' && line[start] <= '9'))
        return -1;
    return start;
}
