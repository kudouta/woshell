English | [日本語](README.ja.md)

# libc — a small C library of our own

Our own implementation of just those C standard library functions that are currently used. It depends on neither the machine nor the terminal.

| File | Functions | Why |
|---|---|---|
| `src/mem.c` | `memcpy`, `memset` | Even with `-ffreestanding`, GCC may turn structure copies and the initialization of large arrays into calls to these. The C standard library is not linked, so we provide them |
| `src/str.c` | `memcmp`, `strchr` | Used by the FAT library (`third_party/fatfs`) |
| `src/fmt.c`, `src/fmt.h` | `printf`, `vprintf`, `sprintf`, `vsprintf` | Formatted output. The caller decides where the output goes by providing `fmt_putc` (for example, the screen and serial port in woshell, the terminal in the terminal demo) |

In this folder, run `make` on Linux, or `wsl make` on Windows.

```
make                # build/libc.a
```

- Add `src/` to the include path of the program that uses it. When linking, put `build/libc.a` right before `-lgcc` (last, apart from `-lgcc`).
- The cross compiler comes with its own `libc.a` (for Linux), so give the path (`libc/build/libc.a`) instead of `-lc`.
- Formats supported by `printf`: `%d %i %u %x %X %o %c %s %p %%`, the flags `-` and `0`, width (a number or `*`), and precision (`%s` only). `l` and `h` are accepted and ignored (int and long are both 32 bits).
- `memmove` is not included because nothing uses it yet. Add it here when it is needed.
- 64-bit division (`__udivdi3` and so on) comes from `libgcc` (`-lgcc`), which is part of the cross compiler.

If a full C library such as newlib is adopted in the future, it will replace this whole folder (the imported library goes in `third_party/`, together with its license).
