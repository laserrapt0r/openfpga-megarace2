#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""src/stellen.h aus Laeufen des Analysebaus (host/bau.sh -DANALYSE) erzeugen: python3 -I tools/stellen.py <Ausgabe>/analyse.txt ...
Die Datei enthaelt nur Adressen."""
import os, sys
n, s, g, u = {}, {}, set(), {}
for f in sys.argv[1:]:
    for l in open(f):
        t = l.split(); a, c, k = t[:3]; a = int(a, 16);
        if len(t) > 9 and int(k): g.add(a); u[a] = u.get(a, 0) + int(t[9])
        n[a] = n.get(a, 0) + int(c); s[a] = s.get(a, 0) + int(k)
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
L = [a - 0x400000 | (0x80000000 if a in g and not u[a] else 0) for a in sorted(s) if s[a] * 25 > n[a]]
t = '''/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Adressen in M.EXE (deutsche Fassung, 1.112.031 Byte); erzeugt von tools/stellen.py */
#define DF_AB 0x44A19Eu                             /* memmove rueckwaerts */
#define DF_BIS 0x44A1AFu
/* Der Streckenfilm-Entpacker kopiert zwischen beliebigen Adressen: Dort gilt jeder Zugriff ueber ESI und EDI als unausgerichtet, auch wo keine
 * Analysefahrt vorbeikam: Das haengt von der Lage der Bildpuffer ab, und jeder abgefangene Zugriff kostet rund 400 Takte */
/* Sprungtafeln des Entpackers, die das Programm nur liest */
#define TAFEL_AB 0x488200u
#define TAFEL_BIS 0x48F800u
#define ENTP_AB 0x4154D0u
#define ENTP_BIS 0x421000u
/* Befehle, deren Operand das Programm zur Laufzeit umschreibt */
static const u32 STELLEN[] = { 0x415544, 0x41674F, 0x4185A8, 0x4185B7, 0x419970, 0x41997F, 0x41A9D3, 0x41BAF0, 0x41CCFF, 0x41ED1F, 0x41ED2E, 0x4200E0, 0x4200EF, 0x420FF2,
    0x442CFD, 0x442D0C, 0x442D13, 0x442D25, 0x442D2F, 0x442D36, 0x457E65, 0x457E6E, 0x457E75, 0x4580E2, 0x4580EC, 0x4580F4 };
/* Befehle, die oft unausgerichtet zugreifen (ohne 0x400000); oberstes Bit: dabei stets auf geraden Adressen. Alle uebrigen faengt notfalls der Kernel ab */
static const u32 SCHIEF[] = {'''
z = ""
for a in L:
    if len(z) > 130: t += "\n   " + z; z = ""
    z += " 0x%x," % a
open(W + "/src/stellen.h", "w").write(t + "\n   " + z + " };\n"); print(len(L), "Stellen")
