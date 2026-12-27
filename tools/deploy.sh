#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Paket und eigene Spieldateien auf die Pocket-Karte kopieren: tools/deploy.sh <SD-Karte> [Spielordner...]
# Ohne Spielordner nur das Paket: genuegt fuer jede neue Fassung, wenn die Spieldateien schon auf der Karte liegen
# Spielordner: je Sprache ein Installationsordner der GOG-Fassung (M.EXE, MEGARACE2.gog, CARS, TEXTE ...)
set -euo pipefail
K="$(realpath "$1")"; shift
S=(); for o in "$@"; do S+=("$(realpath "$o")"); done; cd "$(dirname "$0")/.."
[ -d "$K/Cores" ] && [ -d "$K/Platforms" ] || { echo "$K sieht nicht wie eine Pocket-Karte aus (Cores/ oder Platforms/ fehlt)" >&2; exit 1; }
Z="$(ls -t dist/megarace2-pocket-v*.zip | head -1)"; echo "$Z -> $K"
python3 -I - "$Z" "$K" "${S[@]}" <<'P'
import hashlib, io, os, shutil, sys, zipfile
z, k, *ordner = sys.argv[1:]; soll = {}
with zipfile.ZipFile(z) as f:
    for n in f.namelist(): soll[n] = f.read(n)
C = "Assets/megarace2/common/"
FASSUNG = {"f8649e7e36fa77ee3d812288df3bac55": ("de", "ae6092ebf8704a9fb207cb8351136239"), "a6c3421d5dedfc84b56f11b5b24c3475": ("en", "707cae769d3fb7783fa482c2ba9c2625"), "9b0bc7842f73d18b6d84ff32c7699004": ("fr", "6c272fd4e9e00e9a507c4f65c254f013")}      # MD5 der M.EXE: Sprache, MD5 des Abbilds
WEG = {"dosbox", "__redist", "__support", "app", "set_config", "commonappdata", "univbe", "install", "tmp"}
def summe(p):
    h = hashlib.md5()
    with open(p, "rb") as f:
        while b := f.read(1 << 22): h.update(b)
        os.posix_fadvise(f.fileno(), 0, 0, os.POSIX_FADV_DONTNEED)
    return h.hexdigest()
def packen(sp):
    puffer = io.BytesIO()
    with zipfile.ZipFile(puffer, "w", zipfile.ZIP_DEFLATED) as f:
        for o, ds, ns in os.walk(sp):
            r = os.path.relpath(o, sp); ds[:] = sorted(d for d in ds if r != "." or d.lower() not in WEG)
            for n in sorted(ns):
                if r == "." and not (n.lower() == "m.exe" or n.lower().endswith((".ini", ".dig", ".hlz", ".dat"))) or n.lower().endswith(".pdf"): continue
                i = zipfile.ZipInfo(os.path.normpath(os.path.join(r, n)), (2026, 1, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; f.writestr(i, open(os.path.join(o, n), "rb").read())
    return puffer.getvalue()
os.makedirs(os.path.join(k, C), exist_ok=True)
for sp in ordner:
    da = {n.lower(): os.path.join(sp, n) for n in os.listdir(sp)}
    for q in ("m.exe", "megarace2.gog"): assert q in da, q + " fehlt in " + sp
    m = hashlib.md5(open(da["m.exe"], "rb").read()).hexdigest(); assert m in FASSUNG, "M.EXE in " + sp + " ist keine der geprueften Fassungen"; l, abbild = FASSUNG[m]
    soll[C + "megarace2-%s.zip" % l] = packen(sp)
    gross, name = da["megarace2.gog"], C + "megarace2-%s.gog" % l; ziel = os.path.join(k, name); m = summe(gross)      # rund 900 MB: stueckweise und nur, wenn noch nicht da
    if m != abbild: print("Achtung: MEGARACE2.gog in", sp, "ist nicht die gepruefte Fassung")
    if not (os.path.exists(ziel) and os.path.getsize(ziel) == os.path.getsize(gross) and summe(ziel) == m):
        assert shutil.disk_usage(k).free > os.path.getsize(gross) + (32 << 20), "zu wenig Platz auf der Karte"
        with open(gross, "rb") as f, open(ziel, "wb") as o: shutil.copyfileobj(f, o, 1 << 22); o.flush(); os.fsync(o.fileno()); os.posix_fadvise(o.fileno(), 0, 0, os.POSIX_FADV_DONTNEED)
        assert summe(ziel) == m, "Lesefehler: " + name
    print(m, os.path.getsize(ziel), name, flush=True)
for n, b in soll.items():
    p = os.path.join(k, n); os.makedirs(os.path.dirname(p), exist_ok=True)
    if os.path.exists(p) and os.path.getsize(p) == len(b) and open(p, "rb").read() == b: continue      # unveraendert
    with open(p, "wb") as o: o.write(b); o.flush(); os.fsync(o.fileno())
for n, b in soll.items():
    p = os.path.join(k, n); fd = os.open(p, os.O_RDONLY); os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED); os.close(fd)
    assert open(p, "rb").read() == b, "Lesefehler: " + n
    print(hashlib.md5(b).hexdigest(), len(b), n)
print(len(soll), "Dateien geschrieben und zurueckgelesen")
P
sync -f "$K"
