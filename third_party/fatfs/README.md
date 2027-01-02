English | [日本語](README.ja.md)

# FatFs R0.16 (with patches 1 and 2)

A FAT file system library by ChaN, distributed at <https://elm-chan.org/fsw/ff/>. The license is in `LICENSE.txt`.

It was imported on 2027-01-01. The differences from the distributed files are:

- The official patches `ff16p1.diff` and `ff16p2.diff` were applied to `ff.c`, in that order. Patch 2 fixes vulnerabilities, such as hanging when reading a corrupted FAT disk
- Line endings were changed to LF
- The settings in `ffconf.h` were changed as follows

| Setting | Value | Meaning |
|---|---|---|
| `FF_FS_READONLY` | 1 | Read-only. The write functions are left out |
| `FF_CODE_PAGE` | 437 | Character encoding of names. Japanese (932) is not used because its conversion table takes about 60KB and the terminal font has no Japanese characters |
| `FF_USE_LFN` | 1 | Use long file names (the work area is a static variable) |
| `FF_USE_LABEL` | 1 | Read volume labels |
| `FF_VOLUMES` | 2 | Number of drives. 0 = SCSI, 1 = reserved for the floppy |
| `FF_FS_NORTC` | 1 | Do not use a clock (not needed, since nothing is written) |

exFAT is not used. The three functions needed from `diskio.h` are in `src/disk.c`.

When updating to a new version, also check the official [list of known problems and patches](https://elm-chan.org/fsw/ff/patches.html).
