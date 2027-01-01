#!/usr/bin/env python3
"""コマンドの登録漏れを調べる (make のときに動く)。

使い方: checkhelp.py cmds.h help.c README.md
  - cmds.h の cmd_ の関数が、すべて help.c の help_items と README.md のコマンドの表にあるか
  - help の説明が画面 (85 桁) に収まり、補足が 4 行以内で、ASCII だけか
"""
import re
import sys

COLS = 85
MORE_LINES = 4

header, help_c, readme = (open(p, encoding="utf-8").read() for p in sys.argv[1:4])
commands = set(re.findall(r"^\w[\w ]*\bcmd_(\w+)\(", header, re.M))
errors = []

STR = r'"(?:[^"\\]|\\.)*"'
table = help_c[help_c.index("help_items[] = {"):]
table = table[:table.index("\n};")]
unescape = lambda s: re.sub(r"\\(.)", lambda m: "\n" if m[1] == "n" else m[1], s)
helped = set()
for usage, text, more in re.findall(r"\{ (%s),\s*(%s),\s*((?:%s\s*)+|0) \}" % (STR, STR, STR), table):
    usage, text = unescape(usage[1:-1]), unescape(text[1:-1])
    lines = [unescape(s[1:-1]) for s in re.findall(STR, more)]
    name = usage.split(" ")[0]
    helped.add(name)
    if any(not s.endswith("\n") for s in lines):
        errors.append(f"help.c: {name} の補足に、\\n で終わらない行がある")
    if len(lines) > MORE_LINES:
        errors.append(f"help.c: {name} の補足が {MORE_LINES} 行を超えている")
    for s in [f"{usage}   {text}"] + ["  " + s.rstrip("\n") for s in lines]:
        if len(s) > COLS or not s.isascii():
            errors.append(f"help.c: {name} の説明が {COLS} 桁を超えているか、ASCII でない: {s}")

rows = [line.split(" | ")[0] for line in readme.splitlines() if line.startswith("| `")]
documented = {m for row in rows for m in re.findall(r"`(\w+)", row)}
if not commands or not helped:
    errors.append("checkhelp.py がコマンドを読み取れない (cmds.h か help.c の書き方が変わった)")
errors += [f"help.c の help_items に {n} がない" for n in sorted(commands - helped)]
errors += [f"README.md のコマンドの表に {n} がない" for n in sorted((commands | helped) - documented)]
for e in errors:
    print("error:", e)
sys.exit(1 if errors else 0)
