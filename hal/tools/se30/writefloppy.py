"""1.44MB のフロッピーイメージを、Windows の USB フロッピードライブのディスクへそのまま書き込む。

  python hal\\tools\\se30\\writefloppy.py build\\woshell1440.img [ドライブ (既定 A)]            書き込む
  python hal\\tools\\se30\\writefloppy.py build\\woshell1440.img [ドライブ (既定 A)] --verify   書き込まずに、ディスクとイメージを比べるだけ
  (--yes: 書き込む前の確認を省く, --no-pause: 最後に Enter を待たない)

管理者として開いたコマンドプロンプトか PowerShell で実行する。
書き込む前に次を確認し、どれかが違えば何もせずに終わる:
  - ドライブが A: か B: で、取り外しのできるドライブであること
  - 入っているディスクが 1.44MB (3.5 インチ, 512 バイト x 18 セクタ x 2 面 x 80 トラック) であること
  - イメージがちょうど 1,474,560 バイトであること
書き込んだあと読み戻して、イメージと同じか確認する。
最後に「Result: OK」か「Result: FAILED」を表示し、Enter を押すまでウィンドウを閉じない。
ディスクの中身はすべて上書きされ、Windows からは読めないディスクになる (SE/30 の起動用)。
一度も初期化していない新しいディスクは書けないことがあるので、先に Windows で初期化 (フォーマット) しておく。
"""
import ctypes
import os
import sys
from ctypes import wintypes

USAGE = """Write a 1.44MB floppy image to a disk in a USB floppy drive on Windows.

  python hal\\tools\\se30\\writefloppy.py build\\woshell1440.img [drive (default A)]            write
  python hal\\tools\\se30\\writefloppy.py build\\woshell1440.img [drive (default A)] --verify   only compare the disk with the image
  (--yes: do not ask before writing, --no-pause: do not wait for Enter at the end)

Run it from a Command Prompt or PowerShell opened as administrator.
Everything on the disk is overwritten, and Windows can no longer read it (it is a boot disk for the SE/30).
Format a brand-new disk in Windows first, because writing to an unformatted disk may fail."""

IMAGE_SIZE = 1440 * 1024
TRACK = 18 * 512                    # 1 トラック分ずつ読み書きする

GENERIC_READ = 0x80000000
GENERIC_WRITE = 0x40000000
FILE_SHARE_READ = 1
FILE_SHARE_WRITE = 2
OPEN_EXISTING = 3
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value
DRIVE_REMOVABLE = 2
IOCTL_DISK_GET_DRIVE_GEOMETRY = 0x00070000
FSCTL_LOCK_VOLUME = 0x00090018
FSCTL_UNLOCK_VOLUME = 0x0009001C
FSCTL_DISMOUNT_VOLUME = 0x00090020
MEDIA_F3_1PT44_512 = 2              # 3.5 インチ 1.44MB


class DiskGeometry(ctypes.Structure):
    _fields_ = [("Cylinders", ctypes.c_longlong), ("MediaType", ctypes.c_int),
                ("TracksPerCylinder", wintypes.DWORD), ("SectorsPerTrack", wintypes.DWORD),
                ("BytesPerSector", wintypes.DWORD)]


class Failure(Exception):
    pass


if os.name == "nt":
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.CreateFileW.restype = wintypes.HANDLE
    k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                                wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    k32.DeviceIoControl.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                                    wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD),
                                    wintypes.LPVOID]
    k32.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD,
                             ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.WriteFile.argtypes = [wintypes.HANDLE, wintypes.LPCVOID, wintypes.DWORD,
                              ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.SetFilePointerEx.argtypes = [wintypes.HANDLE, ctypes.c_longlong,
                                     ctypes.POINTER(ctypes.c_longlong), wintypes.DWORD]
    k32.CloseHandle.argtypes = [wintypes.HANDLE]
    k32.GetDriveTypeW.argtypes = [wintypes.LPCWSTR]


ERROR_NOT_READY = 21
ERROR_WRITE_PROTECT = 19


def fail(msg, with_error=True):
    err = ctypes.get_last_error() if with_error else 0
    if err:
        msg += f" (Windows error {err}: {ctypes.FormatError(err).strip()})"
    if err == ERROR_NOT_READY:
        msg += ("\n  There is no disk in the drive, or the disk is not formatted. "
                "Format it as 1.44MB in Windows and try again")
    elif err == ERROR_WRITE_PROTECT:
        msg += "\n  The disk is write-protected. Slide the tab in the corner of the disk so that it covers the hole"
    raise Failure(msg)


def ioctl(h, code, out=None):
    n = wintypes.DWORD()
    buf, size = (ctypes.byref(out), ctypes.sizeof(out)) if out is not None else (None, 0)
    return k32.DeviceIoControl(h, code, None, 0, buf, size, ctypes.byref(n), None)


def verify(h, image):
    """ディスクを先頭から読み、イメージと同じか確認する"""
    n = wintypes.DWORD()
    if not k32.SetFilePointerEx(h, 0, None, 0):
        fail("Cannot go back to the start of the disk")
    for off in range(0, IMAGE_SIZE, TRACK):
        buf = ctypes.create_string_buffer(TRACK)
        if not k32.ReadFile(h, buf, TRACK, ctypes.byref(n), None) or n.value != TRACK:
            fail(f"Reading failed (at byte offset {off})")
        if buf.raw != image[off:off + TRACK]:
            fail(f"The disk does not match the image (in the track starting at byte offset {off})", with_error=False)
        print(f"\rVerifying {(off + TRACK) * 100 // IMAGE_SIZE:3d}%", end="", flush=True)
    print()


def run(path, letter, verify_only, ask):
    image = open(path, "rb").read()
    if len(image) != IMAGE_SIZE:
        fail(f"{path}: the file is {len(image)} bytes (a 1.44MB image is {IMAGE_SIZE} bytes)", False)
    if letter not in ("A", "B"):
        fail("Only floppy drives A: and B: can be used", False)
    if k32.GetDriveTypeW(letter + ":\\") != DRIVE_REMOVABLE:
        fail(f"{letter}: is not a removable drive (is the floppy drive connected?)", False)

    access = GENERIC_READ if verify_only else GENERIC_READ | GENERIC_WRITE
    h = k32.CreateFileW("\\\\.\\" + letter + ":", access, FILE_SHARE_READ | FILE_SHARE_WRITE, None,
                        OPEN_EXISTING, 0, None)
    if h == INVALID_HANDLE_VALUE or h is None:
        fail(f"Cannot open {letter}: (check that you are running as administrator and that a disk is inserted)")
    try:
        geo = DiskGeometry()
        if not ioctl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY, geo):
            fail(f"Cannot read the format of the disk in {letter}:")
        total = geo.Cylinders * geo.TracksPerCylinder * geo.SectorsPerTrack * geo.BytesPerSector
        if geo.MediaType != MEDIA_F3_1PT44_512 or total != IMAGE_SIZE:
            fail(f"The disk in {letter}: is not 1.44MB (media type {geo.MediaType}, {total} bytes)", False)

        if verify_only:
            verify(h, image)
            return f"The disk in {letter}: matches {path}"

        if ask:
            try:
                ans = input(f"This will overwrite EVERYTHING on the 1.44MB disk in {letter}: with {path}. Continue? [y/N] ")
            except EOFError:
                ans = ""
            if ans.strip().lower() != "y":
                fail("Cancelled", False)

        if not ioctl(h, FSCTL_LOCK_VOLUME):
            fail(f"Cannot lock {letter}: (another program is using it. Check that it is not open in Explorer or elsewhere)")
        ioctl(h, FSCTL_DISMOUNT_VOLUME)    # Windows が覚えているファイルシステムの情報を捨てる

        n = wintypes.DWORD()
        for off in range(0, IMAGE_SIZE, TRACK):
            chunk = ctypes.create_string_buffer(image[off:off + TRACK], TRACK)
            if not k32.WriteFile(h, chunk, TRACK, ctypes.byref(n), None) or n.value != TRACK:
                fail(f"Writing failed (at byte offset {off})")
            print(f"\rWriting {(off + TRACK) * 100 // IMAGE_SIZE:3d}%", end="", flush=True)
        print()
        verify(h, image)
        ioctl(h, FSCTL_UNLOCK_VOLUME)
        return f"Wrote {letter}: and read it back; it matches the image. Insert it into the SE/30 and turn on the power"
    finally:
        k32.CloseHandle(h)


def main():
    flags = {a for a in sys.argv[1:] if a.startswith("--")}
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if os.name != "nt" or not 1 <= len(args) <= 2:
        sys.exit(USAGE)
    letter = (args[1] if len(args) > 1 else "A").rstrip(":").upper()
    ok = False
    try:
        print("Result: OK - " + run(args[0], letter, "--verify" in flags, "--yes" not in flags))
        ok = True
    except (Failure, OSError) as e:
        print(f"Result: FAILED - {e}")
    if "--no-pause" not in flags:
        try:
            input("Press Enter to close")
        except EOFError:
            pass
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
