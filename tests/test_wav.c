/**
 * @file test_wav.c
 * @brief wav.c を PC で確認する (make test)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"

static int total, failed;

static void check(const char *what, int ok)
{
    total++;
    if (!ok) {
        failed++;
        printf("NG: %s\n", what);
    }
}

static uint32_t n;
static uint8_t buf[256];

static void put(uint32_t v, int bytes)
{
    while (bytes--) {
        buf[n++] = (uint8_t)v;
        v >>= 8;
    }
}

static void id(const char *s)
{
    memcpy(buf + n, s, 4);
    n += 4;
}

/* WAV を作る。extra = fmt の前に入れるほかのチャンクの長さ (0 なら入れない)、data = data の長さとして書く値 */
static void make(int tag, int ch, uint32_t rate, int bits, uint32_t extra, uint32_t data)
{
    n = 0;
    id("RIFF"); put(0, 4); id("WAVE");
    if (extra) {
        id("LIST"); put(extra, 4);
        n += extra + (extra & 1);
    }
    id("fmt "); put(tag == 0xFFFE ? 40 : 16, 4);
    put((uint32_t)tag, 2); put((uint32_t)ch, 2); put(rate, 4);
    put(rate * (uint32_t)(ch * bits / 8), 4); put((uint32_t)(ch * bits / 8), 2); put((uint32_t)bits, 2);
    if (tag == 0xFFFE) {
        put(22, 2); put((uint32_t)bits, 2); put(3, 4); put(1, 2);
        n += 14;
    }
    id("data"); put(data, 4);
}

/* ぴったりの大きさの領域に写して調べる (範囲の外を読むと、-fsanitize=address が見つける) */
static int parse(uint32_t size, struct pcm *w, uint32_t *off)
{
    uint8_t *p = malloc(size ? size : 1);
    memcpy(p, buf, size);
    const int r = wav_parse(p, size, w);
    *off = r == WAV_OK ? (uint32_t)(w->data - p) : 0;
    free(p);
    return r;
}

int main(void)
{
    struct pcm w;
    uint32_t off;

    make(1, 2, 44100, 16, 0, 40);
    check("16 bit stereo", parse(n + 40, &w, &off) == WAV_OK && w.frames == 10 && w.rate == 44100 &&
          w.channels == 2 && w.bits == 16 && off == 44);
    check("data shorter than its length", parse(n + 10, &w, &off) == WAV_OK && w.frames == 2);
    check("no samples", parse(n, &w, &off) == WAV_ERR_FORMAT);
    make(1, 1, 22050, 8, 5, 7);
    check("odd chunk before fmt", parse(n + 7, &w, &off) == WAV_OK && w.frames == 7 && off == 58);
    make(0xFFFE, 1, 48000, 24, 0, 9);
    check("extensible 24 bit", parse(n + 9, &w, &off) == WAV_OK && w.frames == 3 && w.bits == 24);
    make(3, 1, 44100, 32, 0, 8);
    check("float", parse(n + 8, &w, &off) == WAV_ERR_UNSUPPORTED);
    make(1, 6, 44100, 16, 0, 24);
    check("6 channels", parse(n + 24, &w, &off) == WAV_ERR_UNSUPPORTED);
    make(1, 1, 0, 8, 0, 8);
    check("rate 0", parse(n + 8, &w, &off) == WAV_ERR_UNSUPPORTED);
    make(1, 1, 22050, 8, 0, 0xFFFFFFFFu);
    check("huge data length", parse(n + 8, &w, &off) == WAV_OK && w.frames == 8);
    n = 0; id("RIFF"); put(0, 4); id("WAVE"); id("junk"); put(0xFFFFFFF8u, 4);
    check("huge chunk length", parse(n + 8, &w, &off) == WAV_ERR_FORMAT);
    n = 0; id("RIFF"); put(0, 4); id("WAVE"); id("data"); put(4, 4);
    check("data without fmt", parse(n + 4, &w, &off) == WAV_ERR_FORMAT);
    n = 0; id("FORM"); put(0, 4); id("AIFF");
    check("not a WAV", parse(n, &w, &off) == WAV_ERR_FORMAT);
    make(1, 2, 44100, 16, 0, 40);
    int ok = 1;
    for (uint32_t size = 0; size < n; size++)
        ok &= parse(size, &w, &off) != WAV_OK;
    check("every shorter file", ok);

    printf("wav: %d checks, %d failed\n", total, failed);
    return failed != 0;
}
