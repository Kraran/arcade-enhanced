"""Finds the (French, English) pairs the interface translates: T("fr", "en"),
sub("fr", "en", ...), level_item("fr", "en", ...), fr[]/en[] arrays side by
side, and theme names (.name_fr = "...", .name_en = "...")."""
import re

FUNCS = {"T", "sub", "level_item"}
ESC = {"n": "\n", '"': '"', "\\": "\\", "t": "\t"}


def lex(src):
    toks, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            i = src.find("*/", i) + 2
        elif c == '"':
            j, buf = i + 1, ""
            while src[j] != '"':
                if src[j] == "\\":
                    buf += ESC.get(src[j + 1], "\\" + src[j + 1])
                    j += 2
                else:
                    buf += src[j]
                    j += 1
            if toks and toks[-1][0] == "str":  # adjacent literals join
                toks[-1] = ("str", toks[-1][1] + buf)
            else:
                toks.append(("str", buf))
            i = j + 1
        elif c == "'":
            j = i + 1
            while src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            i = j + 1
        elif c.isalpha() or c == "_":
            j = i
            while j < n and (src[j].isalnum() or src[j] == "_"):
                j += 1
            toks.append(("id", src[i:j]))
            i = j
        elif c.isspace():
            i += 1
        else:
            toks.append(("ch", c))
            i += 1
    return toks


def pairs_in(paths):
    pairs = []
    for path in paths:
        src = open(path, encoding="utf-8").read()
        t = lex(src)
        for k in range(len(t) - 4):
            if (t[k][0] == "id" and t[k][1] in FUNCS and t[k + 1][1] == "(" and t[k + 2][0] == "str"
                    and t[k + 3][1] == "," and t[k + 4][0] == "str"):
                pairs.append((t[k + 2][1], t[k + 4][1]))
        arrays = {}
        for k in range(len(t) - 1):
            if t[k][0] == "id" and t[k][1] in ("fr", "en") and t[k + 1][1] == "[":
                j = k
                while t[j][1] not in ("{", ";", ")"):
                    j += 1
                if t[j][1] != "{":
                    continue
                vals = []
                j += 1
                while t[j][1] != "}":
                    if t[j][0] == "str":
                        vals.append(t[j][1])
                    j += 1
                arrays.setdefault(t[k][1], []).append(vals)
        for fr, en in zip(arrays.get("fr", []), arrays.get("en", [])):
            pairs += list(zip(fr, en))
        pairs += re.findall(r'\.name_fr = "([^"]*)", \.name_en = "([^"]*)"', src)
    out = []
    for p in pairs:
        if p not in out:
            out.append(p)
    return out
