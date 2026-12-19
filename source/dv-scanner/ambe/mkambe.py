"""mkambe.py - work30: builds dv_ambe.c (DV Scanner, apps/dvscan/ambe) from mbelib (ISC; MB = its folder) + dv_ambe_glue.c + dv_ambe_synth.c (this folder).
2026-12-10: moved here from the Dock (CECRT950ProBase tools / src/modules/dv) - the AMBE decoder is the app's, not the firmware's."""
import os, re, sys, math
MB = os.environ.get("MBELIB_DIR", "mbelib")   # folder of the mbelib sources
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "dv_ambe.c")
GLUE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "dv_ambe_glue.c")   # the glue + synthesis (this folder)

def rd(n): return open(MB + "\\" + n, encoding="utf-8", errors="replace").read()

def strip_license(s):
    return re.sub(r"^/\*.*?\*/\s*", "", s, count=1, flags=re.S)

def func(src, name):
    L = src.split("\n")
    for i, l in enumerate(L):
        if re.match(r"^(\w[\w\s\*]*\s)?\*?" + name + r"\s*\(", l) and not l.rstrip().endswith(";"):
            start = i
            if l.startswith(name): start = i - 1                  # the type on the line before
            j = i
            while L[j] != "}": j += 1
            body = "\n".join(L[start:j + 1])
            body = re.sub(r"^(void|int|float|static float|static void)\s*\n?", lambda m: ("static " + m.group(1).replace("static ", "") + ("\n" if "\n" in m.group(0) else " ")), body, count=1)
            return body
    raise SystemExit("no function " + name)

def consts(src):
    s = strip_license(src)
    s = re.sub(r"#ifndef\s+\w+\s*\n#define\s+\w+\s*\n", "", s, count=1)
    s = re.sub(r"\n#endif\s*$", "\n", s.rstrip()) + "\n"
    s = re.sub(r"^(const\s+)", r"static \1", s, flags=re.M)
    s = re.sub(r"^((?:float|int|long int|short|char|unsigned \w+)\s+\w+\s*\[)", r"static const \1", s, flags=re.M)
    return s

ecc = rd("ecc.c"); ambe = rd("ambe3600x2400.c"); mbe = rd("mbelib.c")
parts = []
parts.append(consts(rd("ecc_const.h")))
parts.append(func(ecc, "mbe_checkGolayBlock"))
parts.append(func(ecc, "mbe_golay2312"))
parts.append(consts(rd("mbelib_const.h")))
parts.append(consts(rd("ambe3600x2400_const.h")))
for n in ("mbe_moveMbeParms", "mbe_useLastMbeParms", "mbe_initMbeParms", "mbe_spectralAmpEnhance", "mbe_synthesizeTonefdstar",
          "mbe_synthesizeSilencef"):
    parts.append(func(mbe, n))
parts.append(open(GLUE.replace("dv_ambe_glue.c", "dv_ambe_synth.c"), encoding="utf-8").read())   # work30: the oscillator synthesis
for n in ("mbe_eccAmbe3600x2400C0", "mbe_eccAmbe3600x2400Data", "mbe_decodeAmbe2400Parms", "mbe_demodulateAmbe3600x2400Data",
          "mbe_processAmbe2400Dataf", "mbe_processAmbe3600x2400Framef"):
    parts.append(func(ambe, n))
lic = "\n".join(" *   " + l.strip().lstrip("/").lstrip("*").strip() for l in re.match(r"^/\*(.*?)\*/", ambe, re.S).group(1).strip().split("\n"))
cos_tab = ", ".join("%.7ff" % math.cos(2 * math.pi * i / 256) for i in range(257))
head = open(GLUE, encoding="utf-8").read()
pre, post = head.split("/*@MBELIB@*/")
body = "\n\n".join(parts)
body = ("#pragma GCC diagnostic push\n#pragma GCC diagnostic ignored \"-Wunused-variable\"\n"
        "#pragma GCC diagnostic ignored \"-Wunused-but-set-variable\"\n#pragma GCC diagnostic ignored \"-Wunused-const-variable\"\n"
        "#pragma GCC diagnostic ignored \"-Wsign-compare\"\n" + body + "\n#pragma GCC diagnostic pop\n")
body = body.replace("MBE_COSF (", "dva_cosf (").replace("MBE_COSF(", "dva_cosf(").replace("cosf (", "dva_cosf (").replace("cosf(", "dva_cosf(")
body = body.replace("dva_dva_cosf", "dva_cosf")
pre = pre.replace("@COSTAB@", cos_tab).replace("@MBELIB_LICENSE@", lic)
open(OUT, "w", encoding="utf-8", newline="\n").write(pre + body + post)
print("wrote", OUT, len(pre + body + post), "chars")
