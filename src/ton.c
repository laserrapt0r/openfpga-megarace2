/* SPDX-License-Identifier: GPL-3.0-or-later */
/* ton.c - Tontreiber hinter der Miles-Schnittstelle (INT 66h im Echtmodus): Das Programm mischt selbst in einen Doppelpuffer
 * und fragt nur, welche Haelfte gerade spielt. */
#include "dos.h"
#define DDT 0x1000u                                 /* Beschreibung der Formate */
#define DST 0x1100u                                 /* Zeiger auf beide Haelften, laufende Haelfte */
static int an, fmt; static u32 rate, dauer, n_block, t_block, rest;
static u32 fern(u32 a){ return r16(a + 2) * 16 + r16(a); }
static void block(void){ plat_ton(gm + fern(DST + 4 * r16(DST + 8)), n_block, rate, fmt); }
int vdi(int n, u32 *r, u32 es, u32 ds){
    (void)es; (void)ds; if (n != 0x66) return 0; u32 f = r[AX] & 0xFFFF; r[AX] &= 0xFFFF0000u;
    switch (f) {
    case 0x300: memset(gm + DDT, 0, 0x120); w16(DST + 8, 0xFFFF);
        for (u32 i = 0; i < 4; i++) { u32 a = DDT + 0x10 + 14 * i; gm[DDT + i] = 1; w16(a, 11025); w16(a + 2, 22050); w16(a + 4, 44100); w16(a + 6, 256); w16(a + 8, 16384); w32(a + 10, i > 1); } an = 0; r[AX] |= 1; return 1;
    case 0x301: r[AX] |= DDT & 15; r[DX] = DDT >> 4; r[BX] = 0; r[CX] = DST >> 4; return 1;
    case 0x302: return 1; case 0x303: case 0x304: case 0x305: case 0x306: r[AX] |= 1; if (f > 0x304) an = 0; return 1;
    case 0x401: { fmt = (int)(r[DX] & 3); rate = r[CX] & 0xFFFF; u32 b = fern(DST + 4) - fern(DST); if (!rate || b > 0x8000 || !b) { plat_log("Ton: %u Hz, %u Byte\n", (unsigned)rate, (unsigned)b); return 1; }
        n_block = b >> ((fmt & 1) + (fmt >> 1)); dauer = n_block * 1000000u / rate; rest = 0; t_block = plat_us(); w16(DST + 8, 0); an = 1; plat_log("Ton: %u Hz, Format %d, %u Werte je Haelfte\n", (unsigned)rate, fmt, (unsigned)n_block); block(); return 1; }
    case 0x402: an = 0; w16(DST + 8, 0xFFFF); return 1; case 0x400: case 0x405: return 1; }
    plat_log("Tontreiber %x\n", (unsigned)f); return 1; }
void ton_aus(void){ an = 0; }                       /* das Programm wird neu geladen */
void ton_takt(void){ if (!an) return; u32 t = plat_us(); if (t - t_block < dauer) return; t_block += dauer; if (t - t_block > 200000) t_block = t; w16(DST + 8, r16(DST + 8) ^ 1); block(); }
