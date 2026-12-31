/**
 * @file disk.c
 * @brief FatFs とディスクのドライバーをつなぐ (読み出しだけ)
 *
 * FatFs は、セクターの大きさが 512 バイトの設定で使っている (ffconf.h の FF_MAX_SS)。
 * そのため、ブロックが 512 バイトでない機器 (CD-ROM など) は、使えないことにする。
 */
#include <stdint.h>
#include "ff.h"
#include "diskio.h"
#include "scsi.h"
#include "disk.h"

static int scsi_id = -1;
static uint32_t scsi_blocks;            /* ディスクのブロックの数 (0 = まだ調べていない) */
static int last_err;

void disk_set_scsi(int id)
{
    scsi_id = id;
    scsi_blocks = 0;
    last_err = SCSI_OK;
}

int disk_scsi_id(void)
{
    return scsi_id;
}

int disk_error(void)
{
    return last_err;
}

DSTATUS disk_status(BYTE drive)
{
    return drive == DISK_SCSI && scsi_blocks ? STA_PROTECT : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE drive)
{
    uint32_t blocks, size;
    if (drive != DISK_SCSI || scsi_id < 0)
        return STA_NOINIT;
    scsi_blocks = 0;
    scsi_init();
    last_err = scsi_capacity(scsi_id, &blocks, &size);
    if (last_err == SCSI_OK && size == FF_MAX_SS)
        scsi_blocks = blocks;
    return disk_status(drive);
}

DRESULT disk_read(BYTE drive, BYTE *buf, LBA_t sector, UINT count)
{
    if (disk_status(drive) & STA_NOINIT)
        return RES_NOTRDY;
    if (sector >= scsi_blocks || count > scsi_blocks - sector)
        return RES_PARERR;
    last_err = scsi_read(scsi_id, sector, count, FF_MAX_SS, buf);
    return last_err == SCSI_OK ? RES_OK : RES_ERROR;
}
