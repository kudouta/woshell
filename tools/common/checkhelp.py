#!/usr/bin/env python3
"""コマンドの登録漏れを調べる (make のときに動く)。

使い方: checkhelp.py cmds.h help.c README.md README.ja.md
  - cmds.h の cmd_ の関数が、すべて help.c の help_items と、英語版と日本語版の README のコマンドの表にあるか
  - help の説明が画面 (85 桁) に収まり、補足が 4 行以内で、ASCII だけか
"""
import re
import sys

COLS = 85
MORE_LINES = 4

read = lambda p: open(p, encoding="utf-8").read()
header, help_c = read(sys.argv[1]), read(sys.argv[2])
readmes = sys.argv[3:]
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
        errors.append(f"help.c: the details of {name} have a line that does not end with \\n")
    if len(lines) > MORE_LINES:
        errors.append(f"help.c: the details of {name} are longer than {MORE_LINES} lines")
    for s in [f"{usage}   {text}"] + ["  " + s.rstrip("\n") for s in lines]:
        if len(s) > COLS or not s.isascii():
            errors.append(f"help.c: the text of {name} is wider than {COLS} columns or not ASCII: {s!a}")

if not commands or not helped:
    errors.append("checkhelp.py cannot read the commands (has the format of cmds.h or help.c changed?)")
errors += [f"{n} is missing from help_items in help.c" for n in sorted(commands - helped)]
for path in readmes:
    rows = [line.split(" | ")[0] for line in read(path).splitlines() if line.startswith("| `")]
    documented = {m for row in rows for m in re.findall(r"`(\w+)", row)}
    errors += [f"{n} is missing from the command table in {path}" for n in sorted((commands | helped) - documented)]
for e in errors:
    print("error:", e)
sys.exit(1 if errors else 0)
