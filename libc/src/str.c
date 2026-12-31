/**
 * @file str.c
 * @brief memcmp / strchr (FAT のライブラリー third_party/fatfs が使う)
 */
#ifndef MEM_PREFIX
#define MEM_PREFIX(name) name           /* PC での確認用に名前を変えられるようにする */
#endif

int MEM_PREFIX(memcmp)(const void *a, const void *b, unsigned long n)
{
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p - *q;
    return 0;
}

char *MEM_PREFIX(strchr)(const char *s, int c)
{
    for (; *s != (char)c; s++)
        if (!*s)
            return 0;
    return (char *)s;
}
