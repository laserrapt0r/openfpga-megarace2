/* SPDX-License-Identifier: GPL-3.0-or-later */
/* blitz.h - Pruefbau -DBLITZPRUEF (mit -DPAL_ECHT): schreibt jeden sichtbaren Zustand des Schirms mit, also Bild mal gerade gueltige Palette. Eine Zeile je Wechsel:
 * Z <ms> <Art> <mittlere Helligkeit 0-255> <Helligkeit der Farbe 0>; Art: B neues Bild, BP Bild mit Palette, P nur Palette, L vom System geleerter Schirm */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
static unsigned bz_h[256], bz_n = 1, bz_pal[256];
static unsigned bz_hell(unsigned c){ return ((c >> 16 & 255) * 5 + (c >> 8 & 255) * 9 + (c & 255) * 2) >> 4; }
static void bz_melden(const char *art){ unsigned long long s = 0; for (int i = 0; i < 256; i++) s += (unsigned long long)bz_h[i] * bz_hell(bz_pal[i]); printf("Z %u %s %u %u\n", (unsigned)(of_time_us() / 1000), art, (unsigned)(s / bz_n), bz_hell(bz_pal[0])); }
static void bz_palette(const unsigned *p, const char *art){ if (!memcmp(bz_pal, p, sizeof bz_pal) && art[0] == 'P') return; 
    if (art[0] == 'P') { unsigned long long d = 0; for (int i = 0; i < 256; i++) for (int k = 0; k < 24; k += 8) d += (unsigned long long)bz_h[i] * (unsigned)abs((int)(p[i] >> k & 255) - (int)(bz_pal[i] >> k & 255)); if (d / bz_n / 3 > 11) printf("SPRUNG %u ms: nur Farben, Aenderung %u\n", (unsigned)(of_time_us() / 1000), (unsigned)(d / bz_n / 3)); }
    memcpy(bz_pal, p, sizeof bz_pal); bz_melden(art); }
static void bz_leer(void){ memset(bz_h, 0, sizeof bz_h); bz_h[0] = bz_n = 1; bz_melden("L"); }
static unsigned bz_h2[256], bz_n2;      /* vor der Uebergabe gerechnet, damit die Rechnung nicht zwischen Bild und Farben faellt */
static void bz_bild(const unsigned char *q, int b, int h, const unsigned char *d, int von, int mitte, const unsigned char *d2, int bis){ memset(bz_h2, 0, sizeof bz_h2); bz_n2 = 0;
    for (int y = 0; y < h; y += 5) { const unsigned char *f = y < von || y >= bis ? q : y < mitte ? d : d2; for (int x = y % 7; x < b; x += 7) bz_h2[f[y * b + x]]++, bz_n2++; } }
