/* SPDX-License-Identifier: GPL-3.0-or-later */
/* bildtest.h - nur fuer Pruefbauten (-DBILDTEST): Der Simulator kennt keine Bildwechsel. Hier laeuft ein Bildschirm nach der Uhr mit: Zeilen, Ruecklauf, vorgemerktes Bild,
 * vorgemerkte Palette. BILDTEST=1: fest 525 Zeilen wie am Dock. BILDTEST=2: wechselnde Zeilenzahl wie auf dem Pocket in der Hand; nachgerechnet ist, wie openfpgaOS 1.0.0
 * sie dort nach dem Abstand der Bilder waehlt (github.com/openfpgaOS/openfpgaCore, src/firmware/os/targets/pocket/video.c). BILDTEST=3: das System zaehlt keine
 * Bildwechsel. BILDZEILEN wirkt nur bei BILDTEST=2, denn am Dock lehnt das System andere Zeilenzahlen ab.
 * Je Bild eine Zeile "Z Bild sichtbar_ab uebergeben_um Farben", je Bild ohne seine Farben "BLITZ" */
#include <stdio.h>
#define T_Z(n) ((unsigned)(n) * 32500u >> 10)       /* 780 Punkte bei 24,576 MHz: 31,738 us je Zeile */
static struct { unsigned an, vt, n, benutzt, fest; int wart; unsigned wart_nr; int pal, eigen; unsigned pal_nr; unsigned vor, abst, rep, zeilen, lang, phase, schnell; } bt = { .vt = 525, .fest = BILDTEST == 2 ? BILDZEILEN : 0, .rep = 1, .zeilen = 525, .lang = 557 };
static unsigned bt_grenze(int z){ return BILDTEST != 2 ? 525 : z < 514 ? 514 : z > 750 ? 750 : (unsigned)z; }
static unsigned bt_naechste(void){ return bt.fest ? bt.fest : BILDTEST != 2 || bt.schnell ? 525 : bt.phase + 1 >= bt.rep ? bt.lang : bt.zeilen; }
static unsigned bt_z[64], bt_da[64], bt_farbe[64];      /* je Bild: sichtbar ab; Farben ab */
static void bt_sichtbar(unsigned nr, unsigned t){ bt_z[nr & 63] = t; }
static void bt_bis(unsigned t){ if (!bt.an) bt.an = t; while (t - bt.an >= T_Z(bt.vt) && t - bt.an < 0x80000000u) { bt.an += T_Z(bt.vt); bt.n++; bt.benutzt = 0; int neu = bt.wart; if (bt.wart) bt_sichtbar(bt.wart_nr, bt.an), bt.wart = 0, bt.benutzt = 1; if (bt.eigen && !--bt.eigen) bt_farbe[bt.pal_nr & 63] = bt.an; if (bt.pal) bt.pal--; if (neu) bt.phase = bt.schnell = 0; else if (++bt.phase >= bt.rep) bt.schnell = 1; bt.vt = bt_naechste(); } }
/* das Programm holt den naechsten Bildspeicher: Daran misst das System den Abstand der Bilder */
static void bt_holen(unsigned t){ bt_bis(t); unsigned d = t - bt.vor; if (bt.vor && d > 8333 && d < 200000) { int n = 0; if (bt.abst) { int u = (int)(d - bt.abst); n = ((u < 0 ? -u : u) / 32 + 1) / 2; if (n > 8) n = 8; if (u < 0) n = -n; } bt.abst = d; int p = (int)((d * 32ull + 507) / 1016), v = 525; bt.rep = 1;
        if (p < 514) v = 514, n = 0; else if (p > 750 && p < 1028) bt.rep = 2, v = 514, n = 0; else for (unsigned r = 1; r <= 8; r++) { int q = (p + (int)r / 2) / (int)r; if (q >= 514 && q <= 750) { bt.rep = r; v = q; break; } }
        bt.zeilen = bt_grenze(v); bt.lang = bt_grenze((int)bt_grenze(v + n) + 32); } bt.vor = t; int sch = bt.schnell;      /* zurueckgesetzt wird erst, wenn das Bild zu sehen ist */ unsigned e = (int)(t - bt.an) < 0 ? 0 : t - bt.an;      /* bt_zeigen kann der Uhr voraus sein */
    bt.vt = sch && BILDTEST == 2 && !bt.fest ? bt_grenze((int)(e * 1024 / 32500 + 4)) : bt_naechste(); if (T_Z(bt.vt) <= e) bt.vt = e * 1024 / 32500 + 2; }
static void bt_zeigen(unsigned nr, unsigned t){ bt_bis(t); if (bt.wart) { t = bt.an + T_Z(bt.vt); bt_bis(t); } if (t - bt.an < T_Z(18) && !bt.benutzt) bt_sichtbar(nr, bt.an), bt.benutzt = 1, bt.phase = bt.schnell = 0; else bt.wart = 1, bt.wart_nr = nr; }
static void bt_palette(unsigned nr, unsigned t){ bt_bis(t); bt.pal = bt.pal ? 2 : 1; if (nr) bt.eigen = bt.pal, bt.pal_nr = nr; }      /* 2: vorige noch nicht aufgelegt, diese erst einen Ruecklauf spaeter. nr 0 = Farbwechsel ohne neues Bild */
static void bt_melden(unsigned nr, unsigned t, int pal){      /* das vorvorige Bild ist sicher schon zu sehen */
    bt_da[nr & 63] = t; static unsigned farbig[64]; farbig[nr & 63] = (unsigned)pal; if (nr < 4) return; unsigned a = (nr - 3) & 63; printf("Z %u %u %u %u\n", nr - 3, bt_z[a], bt_da[a], farbig[a]); if (farbig[a] && bt_farbe[a] != bt_z[a]) printf("BLITZ Bild %u: sichtbar ab %u, Farben ab %u\n", nr - 3, bt_z[a], bt_farbe[a]); }
/* Rand der Schutzregel: angenommener Durchgang laenger als der wirkliche (GEFAHR: um so viele us), und wie nah der Ruecklauf ist */
static void bt_rand(unsigned p, unsigned d){ static unsigned n, k; n++; unsigned w = T_Z(bt.vt); if (p + 800 > w) printf("KNAPP %u ms: noch %d us bis zum Ruecklauf\n", (unsigned)(of_time_us() / 1000), (int)(w - p)); if (d > w + 100) printf("GEFAHR %u von %u: angenommen %u us, wirklich %u us, Stelle %u us, %u ms\n", ++k, n, d, w, p, (unsigned)(of_time_us() / 1000)); }
