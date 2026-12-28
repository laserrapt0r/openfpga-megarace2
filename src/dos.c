/* SPDX-License-Identifier: GPL-3.0-or-later */
/* dos.c - LE-Lader und Dienste fuer ein DOS/4GW-Programm: INT 10h, 16h, 21h, 2Fh, 31h, 33h */
#include "dos.h"
#include <stdlib.h>
#define rAX cpu.r[AX]
#define rBX cpu.r[BX]
#define rCX cpu.r[CX]
#define rDX cpu.r[DX]
#define rSI cpu.r[SI]
#define rDI cpu.r[DI]
#define W(x) ((x) & 0xFFFF)
#define AH_ (rAX >> 8 & 255)
#define AL_ (rAX & 255)
static void w_16(u32 *r, u32 v){ *r = (*r & 0xFFFF0000u) | (v & 0xFFFF); }
#define SET16(r, v) w_16(&(r), (v))
static void cf(int c){ cpu.cf = (u32)c; }
int dos_ende, dos_code;

/* ---- LE-Datei: Objekte an feste Plaetze, Zeiger nachtragen */
static u32 l32(const u8 *p){ return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u32 l16(const u8 *p){ return p[0] | (u32)p[1] << 8; }
u8 code_zeiger[N_IP / 8 + 1];                       /* ein Bit je Stelle im Codesegment, auf die die Relokationstabelle zeigt */
int le_laden(const u8 *b, u32 n){
    memset(code_zeiger, 0, sizeof code_zeiger);
    static const u32 ziel[3] = { 0x400000, 0x460000, 0x470000 };
    u32 le = 0, mz = 0;
    for (u32 i = 0; i + 0x40 < n && !le; i += 4) if (b[i] == 'M' && b[i + 1] == 'Z') { u32 o = l32(b + i + 0x3C); if (o >= 0x40 && o < 0x10000 && i + o + 0xB0 < n && !memcmp(b + i + o, "LE\0\0", 4)) { le = i + o; mz = i; } }
    if (!le) return 1;
    const u8 *h = b + le; u32 seiten = l32(h + 0x14), nobj = l32(h + 0x44); if (nobj != 3 || l32(h + 0x28) != 4096) return 2;
    const u8 *ot = h + l32(h + 0x40), *pm = h + l32(h + 0x48), *fp = h + l32(h + 0x68), *fr = h + l32(h + 0x6C); u32 dat = mz + l32(h + 0x80);
    for (int o = 0; o < 3; o++) { const u8 *q = ot + 24 * o; u32 von = l32(q + 12), za = l32(q + 16); if (ziel[o] + l32(q) > HEAP0) return 3;
        for (u32 k = 0; k < za; k++) { u32 s = von - 1 + k, nr = (u32)pm[4 * s] << 16 | (u32)pm[4 * s + 1] << 8 | pm[4 * s + 2], g = nr == seiten ? l32(h + 0x2C) : 4096, d = dat + (nr - 1) * 4096;
            if (d + g > n) return 4;
            memcpy(gm + ziel[o] + k * 4096, b + d, g); } }
    for (int o = 0; o < 3; o++) { const u8 *q = ot + 24 * o; u32 von = l32(q + 12), za = l32(q + 16);
        for (u32 k = 0; k < za; k++) { const u8 *p = fr + l32(fp + 4 * (von - 1 + k)), *e = fr + l32(fp + 4 * (von + k)); u32 basis = ziel[o] + k * 4096;
            while (p < e) { int art = p[0] & 15, fl = p[1]; s32 so = (s16)l16(p + 2); p += 4; u32 zo = *p++, zv = 0; if (fl & 0x40) zo |= (u32)*p++ << 8; if (fl & 3 || zo - 1 > 2) return 5;
                if (art != 2) { if (fl & 0x10) { zv = l32(p); p += 4; } else { zv = l16(p); p += 2; } }
                u32 a = basis + (u32)so; if (art == 7) { w32(a, ziel[zo - 1] + zv); if (zo == 1 && zv < N_IP) code_zeiger[zv >> 3] |= (u8)(1u << (zv & 7)); } else if (art == 2) w16(a, zo == 1 ? FLACH_CS : FLACH_DS); else return 6; } } }
    memset(&cpu, 0, sizeof cpu); cpu.fcw = 0x37F; cpu.res = 1;
    cpu.ip = ziel[l32(h + 0x18) - 1] + l32(h + 0x1C); cpu.r[SP] = ziel[l32(h + 0x20) - 1] + l32(h + 0x24); return 0; }

/* ---- Selektoren: Basis je Eintrag; Echtmodus-Segmente bekommen beim ersten Gebrauch einen eigenen */
static u32 sel_basis[512]; static u8 sel_an[512];
u32 dos_basis(u32 s){ return sel_basis[s >> 3 & 511]; }
static u32 sel_neu(u32 basis){ for (int i = 64; i < 512; i++) if (!sel_an[i]) { sel_an[i] = 1; sel_basis[i] = basis; return (u32)i << 3 | 7; } plat_log("Selektoren aus\n"); return 0; }
static u32 sel_zu(u32 basis){ if (!basis) return FLACH_DS; for (int i = 64; i < 512; i++) if (sel_an[i] && sel_basis[i] == basis) return (u32)i << 3 | 7; return sel_neu(basis); }

/* ---- Vektoren im geschuetzten Modus und fuer den Echtmodus */
static struct { u16 sel; u32 off; } vek[256];
int dos_vektor(int n, u16 *s, u32 *o){ *s = vek[n].sel; *o = vek[n].off; u32 a = *o + dos_basis(*s); return a - STUB >= 1024; }
static void vek_setze(int n, u32 s, u32 o){ vek[n].sel = (u16)s; vek[n].off = o; plat_log("Vektor %02x -> %x:%x\n", n, s, o); }

/* ---- Speicher: DOS-Bloecke unter 640 KB und DPMI-Bloecke darueber */
#define NB 128
typedef struct { u32 a, n; } Blk;
static Blk dosb[NB], heap[NB];
static u32 hole(Blk *t, u32 von, u32 bis, u32 n){             /* erste passende Luecke, Liste ist nach Adresse sortiert */
    int i = 0; u32 a = von; for (; i < NB && t[i].n; i++) { if (t[i].a - a >= n) break; a = t[i].a + t[i].n; }
    if (a + n > bis || a + n < a || t[NB - 1].n) return 0;
    memmove(t + i + 1, t + i, (size_t)(NB - 1 - i) * sizeof *t); t[i].a = a; t[i].n = n; return a; }
static int gib(Blk *t, u32 a){ for (int i = 0; i < NB && t[i].n; i++) if (t[i].a == a) { memmove(t + i, t + i + 1, (size_t)(NB - 1 - i) * sizeof *t); t[NB - 1].n = 0; return 1; } return 0; }
static u32 groesste(Blk *t, u32 von, u32 bis){ u32 a = von, m = 0; for (int i = 0; i < NB && t[i].n; i++) { if (t[i].a - a > m) m = t[i].a - a; a = t[i].a + t[i].n; } return bis - a > m ? bis - a : m; }
static int aendere(Blk *t, u32 a, u32 n, u32 bis){ for (int i = 0; i < NB && t[i].n; i++) if (t[i].a == a) { u32 e = i + 1 < NB && t[i + 1].n ? t[i + 1].a : bis; if (a + n > e) return 0; t[i].n = n; return 1; } return 0; }
#define DOS0 0x20000u
#define DOS1 0x9F000u
static u32 hole_dos(u32 n){ n = (n + 15) & ~15u; return hole(dosb, DOS0, DOS1, n ? n : 16); }
static u32 hole_heap(u32 n){ n = (n + 4095) & ~4095u; u32 a = hole(heap, HEAP0, HEAP_ENDE, n ? n : 4096); if (a) memset(gm + a, 0, n); return a; }

/* ---- Start: PSP, Umgebung, Vektoren */
#define PSP 0x10000u
#define UMG 0x11000u
static u32 dta; static void alle_zu(void);
void dos_start(const char *args){ alle_zu();       /* wie DOS beim Programmende */
    memset(sel_an, 0, sizeof sel_an); memset(sel_basis, 0, sizeof sel_basis); sel_basis[8] = 0x400; /* 0x40 = BIOS-Bereich wie bei DOS/4G */ memset(dosb, 0, sizeof dosb); memset(heap, 0, sizeof heap); dos_ende = 0;
    for (u32 i = 0; i < 256; i++) { vek[i].sel = FLACH_CS; vek[i].off = STUB + 4 * i; gm[STUB + 4 * i] = 0xCF; w32(4 * i, 0xF0000000u + 4 * i); }
    w16(0x413, 639); w16(0x463, 0x3D4); gm[0x449] = 3; w16(0x44A, 80); w16(0x480, 0x1E); w16(0x482, 0x3E); w16(0x41A, 0x1E); w16(0x41C, 0x1E);
    static const char um[] = "PATH=C:\\\0BLASTER=A220 I7 D1 H5 T6\0COMSPEC=C:\\COMMAND.COM\0"; memcpy(gm + UMG, um, sizeof um); u32 e = UMG + sizeof um; w16(e, 1); strcpy((char *)gm + e + 2, "C:\\M.EXE");
    u32 l = (u32)strlen(args); memset(gm + PSP, 0, 256); gm[PSP] = 0xCD; gm[PSP + 1] = 0x20; w16(PSP + 0x2C, sel_neu(UMG)); gm[PSP + 0x80] = (u8)(l ? l + 1 : 0); if (l) { gm[PSP + 0x81] = ' '; memcpy(gm + PSP + 0x82, args, l); } gm[PSP + 0x81 + gm[PSP + 0x80]] = 13;
    dta = PSP + 0x80; cpu.s[CS] = FLACH_CS; cpu.s[DS] = cpu.s[SS] = FLACH_DS; cpu.s[FS] = cpu.s[GS] = 0; cpu_seg(ES, sel_neu(PSP)); cpu.iff = 1; bild_modus = 3; }

/* ---- Bild: Modus 13h und VESA mit 256 Farben */
int bild_modus = 3, bild_b, bild_h, bild_neu, bild_seite; static int planar;
void bild_planar(int hoch){ if (bild_modus != 0x13) return; planar = 1; bild_h = hoch ? 400 : 200; } u32 bild_start; u8 *vram; int vesa_bank; static u32 vesa_zeile;
static const struct { u16 nr, b, h; } vm[] = { { 0x100, 640, 400 }, { 0x101, 640, 480 }, { 0, 0, 0 } };
static int fenster_alt;
/* Menuebild ohne Kopie: Kann die Plattform es direkt aus dem Speicher des Spiels zeigen (ganz_holen gesetzt), bleibt der Bildspeicher vorerst veraltet. ganz_stand 1: Das Bild steht bei ganz_q und muss
 * gezeigt sein, bevor das Spiel weiterlaeuft; 2: gezeigt. Braucht doch jemand den Bildspeicher, holt ganz_fest den Inhalt nach, notfalls aus dem gezeigten Bild: ganz_q kann das Spiel laengst ueberschrieben haben */
u32 ganz_q; int ganz_stand; void (*ganz_holen)(u8 *ziel);
#ifdef GANZ_PRUEF
static u8 ganz_kopie[640 * 480];
#endif
void ganz_fest(void){ if (ganz_stand == 1) memcpy(vram, gm + ganz_q, 640 * 480); else if (ganz_stand) ganz_holen(vram);
#ifdef GANZ_PRUEF                           /* Pruefbau: Kommt aus dem gezeigten Bild wirklich zurueck, was das Spiel hingelegt hatte? */
    if (ganz_stand) { static u32 n; u32 m = 0; for (u32 i = 0; i < 640 * 480; i++) m += vram[i] != ganz_kopie[i]; plat_log("GANZ %u von Stand %d nachgeholt, %u Byte anders\n", (unsigned)++n, ganz_stand, (unsigned)m); }
#endif
    ganz_stand = 0; }
static void modus(int m){ plat_log("Bildmodus %x (n=%llu)\n", m, (unsigned long long)cpu.n); int nr = m & 0x1FF; ganz_fest(); if (fenster_alt) { fenster_alt = 0; memcpy(gm + 0xA0000, vram, 0x10000); } bild_start = 0; vesa_bank = 0; bild_vergessen();
    if (!(m & 0x8000) && !(m < 256 && m & 0x80)) { memset(vram, 0, VRAM_GROSS); memset(gm + 0xA0000, 0, 0x10000); }
    planar = 0; hw_modus(); if (m < 256) { bild_modus = m & 0x7F; bild_b = bild_modus == 0x13 ? 320 : 640; bild_h = bild_modus == 0x13 ? 200 : 400; gm[0x449] = (u8)bild_modus; return; }
    for (int i = 0; vm[i].nr; i++) if (vm[i].nr == nr) { bild_modus = nr; bild_b = vm[i].b; bild_h = vm[i].h; vesa_zeile = vm[i].b; } }
/* Das Fenster bei A0000 ist gewoehnlicher Speicher; beim Umschalten wird es weggeschrieben und neu geholt */
/* Nach vesa_ganz ist das Fenster veraltet (fenster_alt) und wird erst beim naechsten Bankaufruf geholt: Das Spiel ruft ihn vor jedem Zugriff, auch fuer die eingestellte Bank */
static void bank(int b){ if ((u32)b >= VRAM_GROSS >> 16) return; if (b == vesa_bank && !fenster_alt) return; ganz_fest();
    if (!fenster_alt) memcpy(vram + ((u32)vesa_bank << 16), gm + 0xA0000, 0x10000); memcpy(gm + 0xA0000, vram + ((u32)b << 16), 0x10000); fenster_alt = 0; if (b != vesa_bank) bild_neu = 1; vesa_bank = b; }
/* ganzes Bild ab q nach Bank 0 und folgende, danach ist Bank 0 eingestellt */
void vesa_ganz(u32 q){ u32 n = 640 * 480; if (q >= GAST_ALLES - n || bild_modus < 0x100) return;
#ifdef GANZ_PRUEF
    memcpy(ganz_kopie, gm + q, n);
#endif
    if (ganz_holen && bild_h == 480) ganz_q = q, ganz_stand = 1; else memcpy(vram, gm + q, n); vesa_bank = 0; fenster_alt = 1; }
void vesa_banken(void){ if (bild_modus >= 0x100) { if (!fenster_alt) memcpy(vram + ((u32)vesa_bank << 16), gm + 0xA0000, 0x10000); } else if (bild_modus == 0x13 && !planar) memcpy(vram, gm + 0xA0000, 0x10000); }
static void vesa(u32 *r, u32 es_di){
    switch (r[AX] & 255) {
    case 0: { u8 *p = gm + es_di; u32 seg = es_di; memset(p, 0, 256); memcpy(p, "VESA", 4); w16(es_di + 4, 0x102); w32(es_di + 6, (seg >> 4) << 16 | ((seg & 15) + 0xC0)); strcpy((char *)p + 0xC0, "openFPGA"); w32(es_di + 10, 1); w32(es_di + 14, (seg >> 4) << 16 | ((seg & 15) + 0xA0)); w16(es_di + 18, VRAM_GROSS >> 16); u32 q = es_di + 0xA0; for (int i = 0; vm[i].nr; i++, q += 2) w16(q, vm[i].nr); w16(q, 0xFFFF); break; }
    case 1: { int i = 0; u32 nr = r[CX] & 0x1FF; while (vm[i].nr && vm[i].nr != nr) i++; if (!vm[i].nr) { w_16(&r[AX], 0x14F); return; }
        memset(gm + es_di, 0, 256); w16(es_di, 0x1B); gm[es_di + 2] = 7; w16(es_di + 4, 64); w16(es_di + 6, 64); w16(es_di + 8, 0xA000); w32(es_di + 12, 0xC0000100u); w16(es_di + 16, vm[i].b); w16(es_di + 18, vm[i].b); w16(es_di + 20, vm[i].h); gm[es_di + 22] = 8; gm[es_di + 23] = 16; gm[es_di + 24] = 1; gm[es_di + 25] = 8; gm[es_di + 26] = 1; gm[es_di + 27] = 4; gm[es_di + 29] = 1; gm[es_di + 30] = 1; break; }
    case 2: modus((int)(r[BX] & 0xFFFF)); break; case 3: w_16(&r[BX], (u32)bild_modus); break;
    case 5: if (r[BX] >> 8 & 255) { w_16(&r[DX], (u32)vesa_bank); break; } bank((int)(r[DX] & 0xFFFF)); break;
    case 6: w_16(&r[BX], vesa_zeile); w_16(&r[CX], vesa_zeile); w_16(&r[DX], VRAM_GROSS / (vesa_zeile ? vesa_zeile : 640)); break;
    case 7: if (r[BX] & 1) { w_16(&r[CX], bild_start % vesa_zeile); w_16(&r[DX], bild_start / vesa_zeile); break; } bild_start = (r[DX] & 0xFFFF) * vesa_zeile + (r[CX] & 0xFFFF); bild_neu = 1; break;
    default: plat_log("VESA %x\n", (unsigned)r[AX]); w_16(&r[AX], 0x100); return; }
    w_16(&r[AX], 0x4F); }
static void int10(u32 *r, u32 es_di){
    switch (r[AX] >> 8 & 255) {
    case 0: modus((int)(r[AX] & 255)); break; case 0x0F: r[AX] = (r[AX] & 0xFFFF0000u) | (bild_modus == 0x13 ? 40u << 8 : 80u << 8) | (u32)(bild_modus < 256 ? bild_modus : 3); r[BX] &= 0xFFFF00FFu; break;
    case 0x1A: w_16(&r[AX], (r[AX] & 0xFF00) | 0x1A); w_16(&r[BX], 8); break; case 0x12: if ((r[BX] & 255) == 0x10) w_16(&r[BX], 3); break;
    case 1: case 2: case 3: case 5: case 6: case 9: case 0x0E: case 0x0B: break;
    case 0x10: if ((r[AX] & 255) == 0x10) { u32 i = (r[BX] & 255) * 3; dac[i] = r[DX] >> 8 & 63; dac[i + 1] = r[CX] >> 8 & 63; dac[i + 2] = r[CX] & 63; dac_neu = 1; } else if ((r[AX] & 255) == 0x12) { u32 i = (r[BX] & 255) * 3, z = (r[CX] & 0xFFFF) * 3; for (u32 k = 0; k < z && i + k < 768; k++) dac[i + k] = gm[es_di - (r[DI] & 0) + k] & 63; dac_neu = 1; } break;
    case 0x4F: vesa(r, es_di); break;
    default: plat_log("INT 10h AX=%x bei %x\n", (unsigned)r[AX], (unsigned)cpu.ip); } }

/* ---- Maus */
static int mx0, mx1 = 639, my0, my1 = 199;
static void int33(u32 *r){
    if (maus_x < mx0) maus_x = mx0; if (maus_x > mx1) maus_x = mx1; if (maus_y < my0) maus_y = my0; if (maus_y > my1) maus_y = my1;
    switch (r[AX] & 0xFFFF) { case 0: case 0x21: w_16(&r[AX], 0xFFFF); w_16(&r[BX], 2); mx0 = my0 = 0; mx1 = 639; my1 = 199; maus_x = 320; maus_y = 100; break;
    case 3: w_16(&r[BX], (u32)maus_k); w_16(&r[CX], (u32)maus_x); w_16(&r[DX], (u32)maus_y); break; case 4: maus_x = (s16)r[CX]; maus_y = (s16)r[DX]; break;
    case 5: case 6: w_16(&r[AX], (u32)maus_k); w_16(&r[BX], 0); w_16(&r[CX], (u32)maus_x); w_16(&r[DX], (u32)maus_y); break;
    case 7: mx0 = (s16)r[CX]; mx1 = (s16)r[DX]; break; case 8: my0 = (s16)r[CX]; my1 = (s16)r[DX]; break;
    case 0x0B: w_16(&r[CX], (u32)maus_dx); w_16(&r[DX], (u32)maus_dy); maus_dx = maus_dy = 0; maus_zeit = plat_us(); break;
    default: plat_log("Maus %x\n", (unsigned)r[AX]); } }

/* ---- Dateien */
#define NF 20
static int fh[NF];                                  /* 0 = frei, sonst Plattformnummer + 1; 0..4 sind Geraete */
static void alle_zu(void){ for (int i = 5; i < NF; i++) if (fh[i]) { plat_zu(fh[i] - 1); fh[i] = 0; } }
/* Uhrzeit in Hundertstelsekunden seit dem Start; plat_us() laeuft nach 71 Minuten ueber, darum wird aufsummiert */
u32 dos_uhr(void){ static u32 vor; static u64 summe; u32 t = plat_us(); summe += t - vor; vor = t; return (u32)(summe / 10000); }
static void name_aus(char *z, u32 a){ int i = 0; for (; i < 95 && gm[a + (u32)i]; i++) z[i] = (char)gm[a + (u32)i]; z[i] = 0; }
static int f_auf(const char *n, int art){ int h = 5; while (h < NF && fh[h]) h++; if (h == NF) return -4; int p = plat_auf(n, art); if (p < 0) { plat_log("fehlt: %s\n", n); return -2; } fh[h] = p + 1; return h; }
#define FH(h) ((h) < NF && fh[h])
static void int21(void){
    char n[96]; u32 ds = cpu.sb[DS], h = W(rBX);
    switch (AH_) {
    case 0x02: plat_log("%c", (int)(rDX & 255)); return; case 0x09: for (u32 a = ds + rDX; gm[a] != '$'; a++) plat_log("%c", gm[a]); return;
    case 0x06: case 0x0B: rAX &= ~255u; if (AH_ == 0x0B) { spiel_fragt(); if (bios_taste(0) >= 0) rAX |= 255; } return; case 0x07: case 0x08: case 0x01: { static int zweit; if (zweit) { rAX = (rAX & ~255u) | (u32)zweit; zweit = 0; return; } int t = bios_taste(1); if (t < 0) { cpu.ip -= 2; spiel_wartet(); hw_warten(); return; } spiel_frage = 0; if (!(t & 255)) zweit = t >> 8 & 255; rAX = (rAX & ~255u) | ((u32)t & 255); return; }      /* wartet auf eine Taste */
    case 0x0E: rAX = (rAX & ~255u) | 5; return; case 0x19: rAX = (rAX & ~255u) | 2; return; case 0x1A: dta = ds + rDX; return; case 0x2F: rBX = dta - cpu.sb[ES]; return;
    case 0x25: vek_setze((int)AL_, cpu.s[DS], rDX); return; case 0x35: { int v = (int)AL_; cpu_seg(ES, vek[v].sel); rBX = vek[v].off; return; }
    case 0x2A: SET16(rCX, 1996); SET16(rDX, 9 << 8 | 1); rAX &= ~255u; return;
    case 0x2C: { u32 t = dos_uhr(); SET16(rCX, (t / 360000 % 24) << 8 | t / 6000 % 60); SET16(rDX, (t / 100 % 60) << 8 | t % 100); return; }
    case 0x30: rAX = 5; rBX = 0; rCX = 0; return; case 0x33: rDX &= ~255u; return;
    case 0x36: SET16(rAX, 32); SET16(rBX, 20000); SET16(rCX, 512); SET16(rDX, 40000); return;
    case 0x37: SET16(rDX, '/'); return;
    case 0x3B: case 0x39: case 0x3A: cf(0); return;
    case 0x3C: case 0x3D: { name_aus(n, ds + rDX); int k = f_auf(n, AH_ == 0x3C ? 2 : (AL_ & 3) != 0); if (k < 0) { SET16(rAX, (u32)-k); cf(1); } else { SET16(rAX, (u32)k); cf(0); } return; }
    case 0x3E: if (h >= 5 && FH(h)) { plat_zu(fh[h] - 1); fh[h] = 0; } cf(0); return;
    case 0x3F: if (!FH(h)) { cf(h >= 5); rAX = h >= 5 ? 6 : 0; return; } { s32 k = plat_lesen(fh[h] - 1, gm + ds + rDX, rCX); cf(k < 0); rAX = k < 0 ? 5 : (u32)k; return; }
    case 0x40: if (h < 5) { for (u32 i = 0; i < rCX; i++) plat_log("%c", gm[ds + rDX + i]); rAX = rCX; cf(0); return; } if (!FH(h)) { cf(1); rAX = 6; return; } { s32 k = plat_schreiben(fh[h] - 1, gm + ds + rDX, rCX); cf(k < 0); rAX = k < 0 ? 5 : (u32)k; return; }
    case 0x41: name_aus(n, ds + rDX); if (plat_weg(n)) { SET16(rAX, 2); cf(1); } else cf(0); return;
    case 0x42: if (!FH(h)) { cf(1); SET16(rAX, 6); return; } { s32 p = plat_platz(fh[h] - 1, (s32)(W(rCX) << 16 | W(rDX)), (int)AL_); if (p < 0) { cf(1); SET16(rAX, 0x19); return; } SET16(rAX, (u32)p); SET16(rDX, (u32)p >> 16); cf(0); return; }
    case 0x43: name_aus(n, ds + rDX); { int p = plat_auf(n, 0); if (p < 0) { SET16(rAX, 2); cf(1); } else { plat_zu(p); SET16(rCX, 32); cf(0); } return; }
    case 0x44: if (AL_ == 0) { SET16(rDX, h < 5 ? 0x80D3 : 2); cf(0); } else { SET16(rAX, 1); cf(1); } return;
    case 0x47: gm[ds + rSI] = 0; cf(0); return;
    case 0x48: { u32 b = W(rBX) * 16, a = hole_dos(b); if (!a) { SET16(rAX, 8); SET16(rBX, groesste(dosb, DOS0, DOS1) >> 4); cf(1); } else { SET16(rAX, sel_zu(a)); cf(0); } return; }
    case 0x49: cf(0); return; case 0x4A: cf(0); return;
    case 0x4B: name_aus(n, ds + rDX); plat_log("EXEC %s\n", n); SET16(rAX, 2); cf(1); return;
    case 0x4C: case 0x00: plat_log("Programmende %d\n", (int)AL_); dos_ende = 1; dos_code = (int)AL_; cpu.ip = 0; return; case 0x4D: SET16(rAX, 0); return;
    case 0x4E: name_aus(n, ds + rDX); { int p = plat_auf(n, 0); if (p < 0) { SET16(rAX, 0x12); cf(1); return; } u32 g = (u32)plat_platz(p, 0, 2); plat_zu(p); memset(gm + dta, 0, 43); gm[dta + 0x15] = 32; w32(dta + 0x1A, g); const char *q = strrchr(n, '\\'); q = q ? q + 1 : n; for (u32 i = 0; i < 12 && q[i]; i++) gm[dta + 0x1E + i] = (u8)q[i]; cf(0); return; }
    case 0x4F: SET16(rAX, 0x12); cf(1); return; case 0x62: SET16(rBX, sel_zu(PSP)); return;
    case 0xFF: if (W(rDX) == 0x78) { rAX = 0x4734FFFFu; return; } return;
    default: plat_log("INT 21h AX=%x bei %x\n", (unsigned)rAX, (unsigned)cpu.ip); SET16(rAX, 1); cf(1); } }

/* ---- DPMI */
/* Aufruf eines Echtmodus-Dienstes: Register aus dem Block bei ES:EDI, Segmente sind Paragrafen */
static void echt(int n, u32 b){
    u32 r[8] = { r32(b + 0x1C), r32(b + 0x18), r32(b + 0x14), r32(b + 0x10), 0, r32(b + 8), r32(b + 4), r32(b) }; u32 es = r16(b + 0x22), ds = r16(b + 0x24); (void)ds; u32 f = r16(b + 0x20) & ~1u;
    switch (n) { case 0x10: int10(r, es * 16 + W(r[DI])); break; case 0x33: int33(r); break;
    case 0x2F: if ((r[AX] & 0xFFFF) == 0x1500) { w_16(&r[BX], 1); w_16(&r[CX], 3); } else if ((r[AX] & 0xFFFF) == 0x150B) { w_16(&r[AX], 1); w_16(&r[BX], 0xADAD); } else if ((r[AX] & 0xFFFF) == 0x150D) gm[es * 16 + W(r[BX])] = 3; else if ((r[AX] & 0xFFFF) == 0x1510) { u32 q = es * 16 + W(r[BX]); w16(q + 3, 0x100); u32 x = r16(q + 14) + r16(q + 16) * 16; plat_log("CD-Befehl %d, %d %d %d\n", gm[q + 2], gm[x], gm[x + 1], (int)r16(q + 18)); } else plat_log("echt 2F AX=%x\n", (unsigned)r[AX]); break;
    case 0x21: { u32 h = W(r[BX]), p = ds * 16 + W(r[DX]); f &= ~1u; char nm[96];
        switch (r[AX] >> 8 & 255) { case 0x3F: { s32 k = h < NF && fh[h] ? plat_lesen(fh[h] - 1, gm + p, W(r[CX])) : -1; if (k < 0) f |= 1; w_16(&r[AX], k < 0 ? 6 : (u32)k); break; }
        case 0x40: { s32 k = h < NF && fh[h] ? plat_schreiben(fh[h] - 1, gm + p, W(r[CX])) : -1; if (k < 0) f |= 1; w_16(&r[AX], k < 0 ? 6 : (u32)k); break; }
        case 0x3D: { name_aus(nm, p); int k = f_auf(nm, 0); if (k < 0) f |= 1; w_16(&r[AX], (u32)(k < 0 ? -k : k)); break; } case 0x3E: if (h < NF && fh[h]) { plat_zu(fh[h] - 1); fh[h] = 0; } break;
        case 0x42: { s32 k = h < NF && fh[h] ? plat_platz(fh[h] - 1, (s32)(W(r[CX]) << 16 | W(r[DX])), (int)(r[AX] & 255)) : -1; if (k < 0) f |= 1; else { w_16(&r[AX], (u32)k); w_16(&r[DX], (u32)k >> 16); } break; }
        default: f |= 1; plat_log("echt 21 AX=%x\n", (unsigned)r[AX]); } break; }
    default: { if (!vdi(n, r, es, ds)) plat_log("echter INT %02x AX=%x BX=%x\n", n, (unsigned)r[AX], (unsigned)r[BX]); } }
    w32(b + 0x1C, r[AX]); w32(b + 0x18, r[CX]); w32(b + 0x14, r[DX]); w32(b + 0x10, r[BX]); w32(b + 8, r[BP]); w32(b + 4, r[SI]); w32(b, r[DI]); w16(b + 0x20, f); }
static void int31(void){
    cf(0); u32 s = W(rBX) >> 3 & 511;
    switch (W(rAX)) {
    case 0x0000: { u32 q = sel_neu(0); SET16(rAX, q); return; } case 0x0001: sel_an[s] = 0; sel_basis[s] = 0; return; case 0x0002: SET16(rAX, sel_zu(W(rBX) * 16)); return; case 0x0003: SET16(rAX, 8); return;
    case 0x0006: SET16(rCX, sel_basis[s] >> 16); SET16(rDX, sel_basis[s]); return; case 0x0007: sel_basis[s] = W(rCX) << 16 | W(rDX); for (int i = 0; i < 6; i++) if (cpu.s[i] >> 3 == s && i != CS && i != SS) cpu_seg(i, cpu.s[i]); return; case 0x0008: case 0x0009: return;
    case 0x000A: SET16(rAX, sel_neu(sel_basis[s])); return;
    case 0x0100: { u32 a = hole_dos(W(rBX) * 16); if (!a) { SET16(rAX, 8); SET16(rBX, groesste(dosb, DOS0, DOS1) >> 4); cf(1); return; } SET16(rAX, a >> 4); SET16(rDX, sel_neu(a)); return; }
    case 0x0101: { u32 q = W(rDX) >> 3 & 511; if (!gib(dosb, sel_basis[q])) cf(1); sel_an[q] = 0; return; } case 0x0102: if (!aendere(dosb, sel_basis[W(rDX) >> 3 & 511], W(rBX) * 16, DOS1)) { SET16(rAX, 8); cf(1); } return;
    case 0x0200: { u32 v = r32(4 * (rBX & 255)); SET16(rCX, v >> 16); SET16(rDX, v); return; } case 0x0201: w32(4 * (rBX & 255), W(rCX) << 16 | W(rDX)); return;
    case 0x0202: SET16(rCX, FLACH_CS); rDX = STUB; return; case 0x0203: return;
    case 0x0204: SET16(rCX, vek[rBX & 255].sel); rDX = vek[rBX & 255].off; return; case 0x0205: vek_setze((int)(rBX & 255), W(rCX), rDX); return;
    case 0x0300: echt((int)(rBX & 255), cpu.sb[ES] + rDI); return;
    case 0x0301: case 0x0302: plat_log("Echtmodus-Aufruf %04x:%04x\n", (unsigned)r16(cpu.sb[ES] + rDI + 0x2C), (unsigned)r16(cpu.sb[ES] + rDI + 0x2A)); return;
    case 0x0303: SET16(rCX, 0xF000); SET16(rDX, 0xF000); return; case 0x0400: SET16(rAX, 0x5A); SET16(rBX, 5); SET16(rCX, 4); SET16(rDX, 0x0870); return;
    case 0x0500: { u32 a = cpu.sb[ES] + rDI, g = groesste(heap, HEAP0, HEAP_ENDE); memset(gm + a, 0xFF, 0x30); w32(a, g); for (int i = 1; i < 9; i++) if (i != 8) w32(a + 4 * (u32)i, g >> 12); return; }
    case 0x0501: { u32 n = W(rBX) << 16 | W(rCX), a = hole_heap(n); if (!a) { SET16(rAX, 0x8012); cf(1); return; } SET16(rBX, a >> 16); SET16(rCX, a); SET16(rSI, a >> 16); SET16(rDI, a); return; }
    case 0x0502: if (!gib(heap, W(rSI) << 16 | W(rDI))) cf(1); return;
    case 0x0503: { u32 n = ((W(rBX) << 16 | W(rCX)) + 4095) & ~4095u, a = W(rSI) << 16 | W(rDI); if (!aendere(heap, a, n, HEAP_ENDE)) { SET16(rAX, 0x8012); cf(1); return; } SET16(rBX, a >> 16); SET16(rCX, a); return; }
    case 0x0600: case 0x0601: case 0x0602: case 0x0603: case 0x0702: case 0x0703: return; case 0x0604: SET16(rBX, 0); SET16(rCX, 4096); return;
    case 0x0800: SET16(rAX, 0x8001); cf(1); return; case 0x0900: { u32 o = cpu.iff; cpu.iff = 0; rAX = (rAX & ~255u) | o; return; } case 0x0901: { u32 o = cpu.iff; cpu.iff = 1; rAX = (rAX & ~255u) | o; return; } case 0x0902: rAX = (rAX & ~255u) | cpu.iff; return;
    default: plat_log("DPMI %x bei %x\n", (unsigned)W(rAX), (unsigned)cpu.ip); SET16(rAX, 0x8001); cf(1); } }

void dos_int(int n){
    switch (n) {
    case 0x08: w32(0x46C, r32(0x46C) + 1); io_out(0x20, 0x20, 1); return; case 0x09: bios_int9(); return; case 0x1C: case 0x1B: case 0x23: case 0x24: return;
    case 0x10: int10(cpu.r, cpu.sb[ES] + ((rAX >> 8 & 255) == 0x10 ? rDX : rDI)); return; case 0x11: SET16(rAX, 0x4427); return; case 0x12: SET16(rAX, 639); return;
    case 0x16: { int h = (int)AH_ & 15; if (h == 1) { int t = bios_taste(0); cpu.res = t >= 0; if (t >= 0) SET16(rAX, (u32)t); } else if (h == 0) { int t = bios_taste(1); if (t < 0) { cpu.ip -= 2; hw_warten(); return; } SET16(rAX, (u32)t); } else if (h == 2) rAX &= ~255u; return; }
    case 0x1A: { u32 t = r32(0x46C); SET16(rCX, t >> 16); SET16(rDX, t); rAX &= ~255u; return; }
    case 0x21: int21(); return; case 0x2F: if (W(rAX) == 0x1500) { SET16(rBX, 1); SET16(rCX, 3); } else if (W(rAX) != 0x1600 && W(rAX) != 0x1686) plat_log("INT 2F AX=%x\n", (unsigned)W(rAX)); return;
    case 0x31: int31(); return; case 0x33: int33(cpu.r); return;
    default: if (n >= 8 && n < 16) { io_out(0x20, 0x20, 1); return; } plat_log("INT %02x AX=%x bei %x\n", n, (unsigned)rAX, (unsigned)cpu.ip); } }
#ifdef KURZRENNEN                           /* Pruefbau: Speicherlage des Spiels */
void dos_lage(void){ u32 n = 0, b = 0, d = 0; for (int i = 0; i < NB; i++) { if (heap[i].n) n++, b += heap[i].n; if (dosb[i].n) d += dosb[i].n; } plat_log("LAGE Bloecke %u, belegt %u KB, groesste Luecke %u KB, DOS %u KB\n", (unsigned)n, (unsigned)b / 1024, (unsigned)groesste(heap, HEAP0, HEAP_ENDE) / 1024, (unsigned)d / 1024); }
#endif
