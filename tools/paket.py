#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""SD-Karten-Paket bauen: python3 -I tools/paket.py -> dist/megarace2-pocket-v<version>.zip
Enthaelt KEINE Spieldateien; der Nutzer legt sie selbst nach Assets/megarace2/common/.
SPIEL=<Ordner mit den Spieldateien>: prueft zusaetzlich, dass kein Abschnitt daraus im Paket steckt."""
import argparse, hashlib, json, os, re, struct, zipfile
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AUTOR, KURZ, PLATT, URL = "laserrapt0r", "MegaRace2", "megarace2", "https://github.com/laserrapt0r/openfpga-megarace2"; KERN = AUTOR + "." + KURZ
SPRACHEN = (("de", "Deutsch"), ("en", "English"), ("fr", "Francais")); IDS = (4, 5)
RBF = "mr25.rbf_r"
# Bitstream und OS aus fpga/, sie gehoeren zusammen (fpga/README.md)
EIGEN = {"os.bin": "d99c6b89aa7cb9f172ed2b128b63acf5c42e9c91b58d9a9907553552806a4204", RBF: "2b675d9e4bbf5f54a201c366b3fb9aae410c453a01c8dd05ca9b980e81cafcfd"}

AUS_AN = ("Off", "On")
EINSTELLUNGEN = (      # Name, id, erstes Bit, Maske, Auswahl der Reihe nach
    ("Races and videos", 1, 0, 1, ("400 lines (original)", "480 lines")),
    ("Cheat: Top speed +33%", 2, 4, 1, AUS_AN),
    ("Cheat: No damage", 3, 14, 1, AUS_AN),
    ("Cheat: Endless ammo", 4, 15, 1, AUS_AN),
    ("Cheat: Money", 5, 12, 3, ("Off", "$99,999 in new game", "Always $99,999")),
    ("Cheat: Start track", 6, 16, 7, ("Off", "Tibet", "E-Terrestrial", "Moonbase 9", "Bayou", "Bronx")),
    ("Cheat: Laps", 7, 8, 15, ("Off", "1 lap", "2 laps", "3 laps", "4 laps", "5 laps")),
    ("Cheat: Track map", 8, 5, 1, AUS_AN),
    ("Cheat: Quit = finish", 9, 6, 1, AUS_AN),
    ("Mouse speed (Dock)", 10, 20, 3, ("Normal", "Slow", "Very slow", "Fast")))
# Analogizer: Register, Bits und Ids wie in der Vorlage des SDK (ANALOGIZER_SETTINGS) und ohne die Spielerwahl.
# "Video H/V Offset" fehlen: Der Bitstream wertet die Werte nicht aus
ANALOG = (("Enable Analogizer", 20, 15, 1, AUS_AN),
    ("Analogizer Video Out", 60, 10, 15, ("RGBS", "RGsB", "YPbPr", "Y/C NTSC", "Y/C PAL", "SC 0% RGBHV", "SC 50% RGBHV", "SC HQ2x RGBHV")),
    ("Analogizer 15kHz Timing", 61, 18, 3, ("240p", "480i NTSC", "576i PAL")),
    ("Pocket LCD", 70, 16, 3, ("On", "Off")))
SNAC = (("SNAC Adapter", 40, 0, 31, (("None", 0), ("PSX", 0x10), ("PSX Fast", 0x11))),)
assert all(len(x) < 24 for e in EINSTELLUNGEN + ANALOG for x in (e[0],) + e[4]) and len(EINSTELLUNGEN + ANALOG + SNAC) <= 16

# ---- Bilder: vollstaendig hier gezeichnet, keine Grafik aus dem Spiel

def zeichen():
    t = open(W + "/tools/schrift.h", encoding="utf-8").read(); return [[int(x, 0) for x in z.split(",")] for z in re.findall(r"\{([0-9A-Fa-fx,]+)\}", t)]
def kodieren(b, w, h):          # Pocket-Format: 90 Grad gegen den Uhrzeigersinn, je Pixel [Helligkeit, 0]
    o = bytearray()
    for x in range(w - 1, -1, -1):
        for y in range(h): o += bytes((b[y][x], 0))
    return bytes(o)
def schrift(b, t, x0, y0, g, hell, schatten=None):
    F = zeichen()
    for d, f in (((g // 2, schatten),) if schatten is not None else ()) + ((0, hell),):
        for i, c in enumerate(t):
            for s, z in enumerate(F[ord(c) - 32]):
                for r in range(8):
                    if z >> r & 1:
                        for y in range(g):
                            for x in range(g): b[y0 + r * g + y + d][x0 + (i * 6 + s) * g + x + d] = f
def bilder():
    p = [[0] * 521 for _ in range(165)]; schrift(p, "MegaRace 2", 24, 54, 8, 255)
    s = [[0] * 36 for _ in range(36)]; schrift(s, "MR2", 1, 11, 2, 255)
    return kodieren(p, 521, 165), kodieren(s, 36, 36)

def j(o): return (json.dumps(o, indent=4) + "\n").encode()
def liste(n, i, b, m, opt, reg): return {"name": n, "id": i, "type": "list", "enabled": True, "persist": True, "address": reg, "defaultval": 0, "mask": "0x%08X" % (0xFFFFFFFF & ~(m << b)),
    "options": [{"value": "0x%X" % (w << b), "name": o} for o, w in (x if isinstance(x, tuple) else (x, w) for w, x in enumerate(opt))]}
def lies(p): return open(p, "rb").read()

def main():
    a = argparse.ArgumentParser(); a.add_argument("--datum", default="2026-12-31")
    a.add_argument("--sdk", default=os.environ.get("OPENFPGA_SDK") or os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "openfpga-breakfree/openfpgaSDK-1.0.0")); a = a.parse_args()
    version = re.search(r'#define VERSION "([^"]+)"', open(W + "/pocket/main.c", encoding="utf-8").read())[1]
    man = {z.split()[1][2:]: z.split()[0] for z in open(a.sdk + "/runtime/MANIFEST") if z.strip() and z[0] != "#"}
    rt = {}
    rt["loader.bin"] = lies(a.sdk + "/runtime/pocket/loader.bin"); assert hashlib.md5(rt["loader.bin"]).hexdigest() == man["pocket/loader.bin"]
    for n, summe in EIGEN.items(): rt[n] = lies(W + "/fpga/" + n); assert hashlib.sha256(rt[n]).hexdigest() == summe, n
    slot = lambda i, n, e, **k: dict({"id": i, "name": n, "required": False, "parameters": 0, "extensions": e, "deferload": True}, **k)
    slots = [{"id": 0, "name": "Game", "required": True, "parameters": 275, "extensions": ["json"]}, slot(1, "OS Binary", ["bin"]), slot(2, "OS Config", ["ini"]), slot(3, "Application", ["elf"])]
    slots += [slot(i, n, [n[-3:]]) for i, n in zip(IDS, ("CD image .gog", "Game files .zip"))]
    # Das OS schreibt die Groesse der Sicherung fest an Platz 9 der Slot-Tabelle: Slot 10 muss der zehnte Eintrag sein, und alle davor
    # muessen eine Datei haben. Id 8 und 9 sind fuer Sicherungen vergeben, deshalb 20.
    slots += [slot(6, "Unused 1", ["ini"]), slot(7, "Unused 2", ["ini"]), slot(20, "Unused 3", ["ini"])]
    slots += [{"id": 10, "name": "Settings and Saves", "required": False, "parameters": "0x84", "nonvolatile": True, "address": "0x20100000", "size_maximum": "0x40000", "extensions": ["sav"]}]
    assert [s["id"] for s in slots].index(10) == 9
    bild, icon = bilder(); K = "Cores/%s/" % KERN; C = "Assets/%s/common/" % PLATT; d = {}
    M = {"magic": "APF_VER_1"}
    d[K + "core.json"] = j({"core": dict(M, metadata={"platform_ids": [PLATT], "shortname": KURZ, "description": "MegaRace 2 (DOS, 1996) on openfpgaOS. Bring your own files.", "author": AUTOR, "url": URL, "version": version, "date_release": a.datum},
        framework={"target_product": "Analogue Pocket", "version_required": "2.2", "sleep_supported": False, "dock": {"supported": True, "analog_output": False}, "hardware": {"link_port": True, "cartridge_adapter": 0}},
        cores=[{"name": RBF[:4], "id": 0, "filename": RBF, "chip32_vm": "loader.bin"}])})
    d[K + "data.json"] = j({"data": dict(M, data_slots=slots)})
    d[K + "audio.json"] = j({"audio": M}); d[K + "variants.json"] = j({"variants": dict(M, variant_list=[])}); d[K + "interact.json"] = j({"interact": dict(M, variables=[
        # Namen hoechstens 23 Zeichen, hoechstens 16 Eintraege. Alle teilen sich ein Register (pocket/bild.c, EINST_ZEILEN; Bits in src/dos.h). In der
        # Maske stehen die Bits, die der Eintrag nicht anfasst
        liste(*e, "0xF700000C") for e in EINSTELLUNGEN] + [liste(*e, "0xF7000000") for e in ANALOG + SNAC], messages=[])})
    d[K + "input.json"] = j({"input": dict(M, controllers=[{"type": "default", "mappings": [{"id": i, "name": n, "key": ("pad_trig_" if k in "lr" else "pad_btn_") + k} for i, (n, k) in enumerate(
        (("Accelerate / Yes", "a"), ("Brake / Back / No", "b"), ("Next front weapon", "x"), ("Next rear weapon", "y"), ("Fire backward", "l"), ("Fire forward", "r"), ("Pause / Back", "start"), ("Enter", "select")))]}])})
    # Reihenfolge der Skalierer-Plaetze gibt das OS vor (SDK-Vorlage), Platz 5 ist im eigenen Bitstream 640 x 400 statt 400 x 300
    d[K + "video.json"] = j({"video": dict(M, scaler_modes=[{"width": w, "height": h, "aspect_w": x, "aspect_h": y, "rotation": 0, "mirror": 0} for w, h, x, y in
        ((320, 240, 4, 3), (320, 200, 4, 3), (320, 224, 10, 7), (320, 256, 5, 4), (320, 288, 10, 9), (640, 400, 4, 3), (256, 240, 4, 3), (640, 480, 4, 3))])})
    d[K + "icon.bin"] = icon; d[K + "loader.bin"] = rt["loader.bin"]; d[K + RBF] = rt[RBF]
    for k, sprache in SPRACHEN: d["Assets/%s/%s/MegaRace 2 (%s).json" % (PLATT, KERN, sprache)] = j({"instance": dict(M, data_slots=[{"id": i, "filename": n} for i, n in
        ((1, "os.bin"), (2, "megarace2.ini"), (3, "megarace2.elf")) + tuple((i, "megarace2-%s.%s" % (k, e)) for i, e in zip(IDS, ("gog", "zip"))) + ((6, "megarace2.ini"), (7, "megarace2.ini"), (20, "megarace2.ini"), (10, "megarace2-%s.sav" % k),)])})
    elf = lies(W + "/build/megarace2.elf"); assert elf[:5] == b"\x7fELF\x01" and struct.unpack_from("<H", elf, 18)[0] == 243
    assert b"ABWEICHUNG" not in elf and b"tasten.txt" not in elf and b"STAT %u" not in elf and version.encode() in elf, "megarace2.elf ist ein Pruefbau oder veraltet"
    d[C + "os.bin"] = rt["os.bin"]; d[C + "megarace2.elf"] = elf; d[C + "megarace2.ini"] = b"[os]\r\nGAME=MEGARACE2\r\nINSTANCE=MEGARACE2\r\nELF=megarace2.elf\r\n"
    d["Platforms/%s.json" % PLATT] = j({"platform": {"category": "Computer", "name": "MegaRace 2", "year": 1996, "manufacturer": "Cryo Interactive"}})
    d["Platforms/_images/%s.bin" % PLATT] = bild
    # Fuer openFPGA Library, pupdate und Pocket Sync: KI-Angabe (openfpga-ai-check) und Beschreibung
    d[K + "updaters.json"] = j({"declare_ai": ["Claude"]})
    crlf = lambda t: t.replace("\r\n", "\n").replace("\n", "\r\n").encode()
    d[K + "info.txt"] = d["MEGARACE2_INSTALL.txt"] = crlf(open(W + "/docs/INSTALL.txt", encoding="utf-8").read())
    t = "MegaRace 2 core for Analogue Pocket: license texts and notices of all parts"
    for n, p in (("MegaRace 2 core - LICENSE", W + "/LICENSE"), ("openfpgaOS SDK - LICENSE", a.sdk + "/LICENSE"), ("openfpgaOS SDK - NOTICE", a.sdk + "/NOTICE"), ("openfpgaCore - NOTICE", W + "/docs/openfpgaCore_NOTICE.txt"), ("openfpgaCore - license texts of its parts", W + "/docs/openfpgaCore_LICENSES.txt"), ("VexiiRiscv and SpinalHDL - LICENSE", W + "/docs/VexiiRiscv_LICENSE.txt"), ("musl - COPYRIGHT", a.sdk + "/src/sdk/musl/COPYRIGHT"), ("GCC Runtime Library Exception", W + "/docs/GCC_RUNTIME_EXCEPTION.txt")):
        t += "\n\n==== %s ====\n\n%s" % (n, open(p, encoding="utf-8", errors="replace").read())
    t += "\n\n==== Cephes ====\n\nmegarace2.elf uses polynomial coefficients for sine, cosine and arctangent from the\nCephes Math Library by Stephen L. Moshier, https://www.netlib.org/cephes/\n"
    t += "\n\n==== Modified files ====\n\nmr25.rbf_r and os.bin are a modified build of openfpgaCore 1.0.0. The changes are listed in\n%s/tree/main/fpga\n" % URL
    d[K + "LICENSE.txt"] = crlf(t)
    # Obergrenzen des Pocket (Zeichen): Beschreibung 63, Kurzname und Autor 31, Knopfnamen 19
    m = json.loads(d[K + "core.json"])["core"]["metadata"]; assert len(m["description"]) <= 63 and len(m["shortname"]) <= 31 and len(m["author"]) <= 31 and len(m["version"]) <= 31
    for x in json.loads(d[K + "input.json"])["input"]["controllers"][0]["mappings"]: assert len(x["name"]) <= 19, x
    # Sperre: kein Spielinhalt im Paket
    for n in d: assert not n.lower().endswith((".exe", ".gog", ".zip", ".hlz", ".ubb", ".dig")), n
    sp = os.environ.get("SPIEL")
    if sp:
        alles = {n: i for n, i in d.items()}
        for o in ("src", "pocket", "host", "tools", "docs", "fpga"):
            for n in (n for n in os.listdir(os.path.join(W, o)) if os.path.isfile(os.path.join(W, o, n))): alles[o + "/" + n] = lies(os.path.join(W, o, n))
        fenster = {}
        for n, i in alles.items():
            for p in range(0, len(i) - 32, 32): fenster.setdefault(i[p:p + 32], n)
        z = 0; quellen = []                 # jede Stelle der Spieldateien gegen alle 32-Byte-Stuecke von Paket und Quellen
        for q in sorted(n for n in os.listdir(sp) if n.endswith(".zip")):
            with zipfile.ZipFile(os.path.join(sp, q)) as f: quellen += [(q + ":" + n, f.read(n)) for n in f.namelist() if not n.endswith("/")]
        for q, b in quellen:
            for v in range(0, len(b) - 32, 1 if len(b) < 4 << 20 else 5):
                s = b[v:v + 32]
                if s in fenster and len(set(s)) > 12: print("GLEICH", fenster[s], q, hex(v), s); z += 1
        assert not z, "Spieldaten im Paket oder in den Quellen"
        print("Gegenprobe: kein Abschnitt aus", len(quellen), "Spieldateien in Paket und Quellen")
    os.makedirs(W + "/dist", exist_ok=True); z = W + "/dist/megarace2-pocket-v%s.zip" % version; dt = tuple(map(int, a.datum.split("-"))) + (0, 0, 0)
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:
        for n in sorted(d): i = zipfile.ZipInfo(n, dt); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; f.writestr(i, d[n])
    print(z, os.path.getsize(z), hashlib.md5(lies(z)).hexdigest())
    for n, (w, h) in (("plattform", (521, 165)), ("symbol", (36, 36))):
        b = bild if n == "plattform" else icon
        with open(W + "/build/%s.ppm" % n, "wb") as f: f.write(b"P6\n%d %d\n255\n" % (w, h) + b"".join(bytes((b[((w - 1 - x) * h + y) * 2],)) * 3 for y in range(h) for x in range(w)))
main()
