/**
 * @file disk.h
 * @brief FatFs (third_party/fatfs) とディスクのドライバーをつなぐ
 *
 * FatFs が呼ぶ関数 (disk_status、disk_initialize、disk_read) は、FatFs の diskio.h に宣言がある。
 * ドライブの番号は、0 が SCSI。1 はフロッピーのために空けてある (今は使えない)。
 */
#ifndef DISK_H
#define DISK_H

/** SCSI のドライブの番号 */
#define DISK_SCSI (0)

/**
 * @brief ドライブ 0 として使う SCSI の機器を決める (このあと f_mount でディスクを調べ直すこと)
 * @param id 機器の ID (0-6)
 */
void disk_set_scsi(int id);

/**
 * @brief ドライブ 0 として使っている SCSI の機器の ID
 * @return ID。決めていなければ -1
 */
int disk_scsi_id(void);

/**
 * @brief 最後にディスクを読んだときの、SCSI の結果
 * @return SCSI_OK か SCSI_ERR_*
 */
int disk_error(void);

#endif
