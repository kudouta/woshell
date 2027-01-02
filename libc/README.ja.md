# libc — 自前の小さな C ライブラリー

[English](README.md) | 日本語

C の標準ライブラリーのうち、今使っている関数だけを自前で実装しています。機種にも端末にも依存しません。

| ファイル | 関数 | 理由 |
|---|---|---|
| `src/mem.c` | `memcpy`、`memset` | GCC は `-ffreestanding` でも、構造体のコピーや大きな配列の初期化をこれらの呼び出しに置き換えることがある。C の標準ライブラリーをリンクしないので、自前で用意する |
| `src/str.c` | `memcmp`、`strchr` | FAT のライブラリー（`third_party/fatfs`）が使う |
| `src/fmt.c`、`src/fmt.h` | `printf`、`vprintf`、`sprintf`、`vsprintf` | 書式付き出力。出力先は、使う側が `fmt_putc` を用意して決める（例：woshell では画面とシリアル、端末デモでは端末） |

このフォルダーで、Linux では `make` を、Windows では WSL から `wsl make` を実行します。

```
make                # build/libc.a
```

- 使う側は、インクルードパスに `src/` を加えます。リンクのときは、`build/libc.a` を `-lgcc` のすぐ前に並べます（`-lgcc` を除けば最後です）。
- クロスコンパイラーにも同じ名前の `libc.a`（Linux 用）があるので、`-lc` ではなくパス（`libc/build/libc.a`）で指定します。
- `printf` で使える書式：`%d %i %u %x %X %o %c %s %p %%`、フラグ `-` `0`、幅（数字か `*`）、精度（`%s` だけ）。`l` と `h` は、書式の中にあっても無視します（int と long は、どちらも 32 ビットのため）。
- `memmove` は、今は使っていないので入れていません。必要になったらここに足します。
- 64 ビットの割り算（`__udivdi3` など）は、クロスコンパイラーに付いてくる `libgcc`（`-lgcc`）が提供しています。

将来、newlib などの本格的な C ライブラリーを入れるときは、このフォルダー全体を置き換えます（取り込んだものは `third_party/` に置き、ライセンスの文書も一緒に置きます）。
