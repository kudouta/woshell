/**
 * @file wav.c
 * @brief RAM に読み込んだ WAV ファイルの内容を調べる
 */
#include "wav.h"

#define FMT_PCM        (1u)
#define FMT_EXTENSIBLE (0xFFFEu)        /* 本当の形式が後ろに入っている */

static uint32_t le16(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | le16(p + 2) << 16;
}

static int is_id(const uint8_t *p, const char *id)
{
    return p[0] == (uint8_t)id[0] && p[1] == (uint8_t)id[1] && p[2] == (uint8_t)id[2] && p[3] == (uint8_t)id[3];
}

int wav_parse(const uint8_t *p, uint32_t size, struct pcm *out)
{
    int have_fmt = 0;
    if (size < 12 || !is_id(p, "RIFF") || !is_id(p + 8, "WAVE"))
        return WAV_ERR_FORMAT;
    /* チャンク (名前 4 バイト、長さ 4 バイト、中身) が並ぶ。長さが奇数なら、後ろに 1 バイト空く */
    for (uint32_t at = 12; at <= size && size - at >= 8;) {
        const uint8_t *const body = p + at + 8;
        const uint32_t room = size - at - 8;
        const uint32_t len = le32(p + at + 4);
        if (is_id(p + at, "fmt ")) {
            if (len < 16 || len > room)
                return WAV_ERR_FORMAT;
            uint32_t tag = le16(body);
            if (tag == FMT_EXTENSIBLE && len >= 26)
                tag = le16(body + 24);
            const uint32_t channels = le16(body + 2), bits = le16(body + 14);
            out->rate = le32(body + 4);
            if (tag != FMT_PCM || channels < 1 || channels > 2 || (bits != 8 && bits != 16 && bits != 24) ||
                out->rate < PCM_RATE_MIN || out->rate > PCM_RATE_MAX)
                return WAV_ERR_UNSUPPORTED;
            out->channels = (uint8_t)channels;
            out->bits = (uint8_t)bits;
            have_fmt = 1;
        } else if (is_id(p + at, "data")) {
            if (!have_fmt)
                return WAV_ERR_FORMAT;
            out->data = body;
            out->frames = (len < room ? len : room) / (out->bits / 8u * out->channels);
            return out->frames ? WAV_OK : WAV_ERR_FORMAT;
        }
        if (len >= room)
            break;
        at += 8 + len + (len & 1);
    }
    return WAV_ERR_FORMAT;
}
