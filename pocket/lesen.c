/* SPDX-License-Identifier: GPL-3.0-or-later */
/* lesen.c - Lesen von der Speicherkarte. Jeder Lesebefehl an den Pocket braucht viele Millisekunden, bis Daten kommen, und das OS haelt das Programm so lange
 * an. Der Streckenfilm braucht im Mittel 340 KB je Sekunde. Darum holt der Vorleser die naechsten Stuecke des CD-Abbilds nebenher (of_file_read_async), waehrend
 * das Spiel weiterlaeuft. Klappt das nicht, wird gelesen wie sonst auch */
#include <stdio.h>
#include <string.h>
#include "of.h"
#include "../src/dos.h"
#include "../src/platte.h"
#include "lesen.h"
#include "../src/jit.h"
#define VL_B 65536u                         /* Stueck: das Groesste, was das OS auf einmal nimmt */
#define VL_N 8
#define VL_WEIT 4u                          /* so viele Stuecke im Voraus */
static u8 vl[VL_N][VL_B] __attribute__((aligned(64))); static u32 vl_nr[VL_N], vl_alt[VL_N], vl_z;      /* Nummer des Stuecks + 1, 0 = leer; zuletzt gebraucht */
static int vl_i = -1, vl_aus = 1, vl_fehler; static u32 slot, vl_seit; static volatile int vl_da, vl_err; static FILE *rohf[2]; static u32 gr[2]; struct lese_zahlen lese_z;
static void fertig(int t, int r){ (void)t; vl_err = r; vl_da = 1; }
/* Waehrend roh_lesen auf die Karte wartet, wird auf Vorrat uebersetzt */
static int wartet; static void voraus(void){ jit_voraus(500); }
/* Das OS ruft auf seinem eigenen, sehr kleinen Stapel: Der Uebersetzer bekommt einen eigenen */
void lesen_nutzen(void){
    static u32 stapel[4096] __attribute__((aligned(16))); if (!wartet) return;
#ifdef MESSEN
    static u32 frei; if (!frei) { frei = 1; for (int i = 0; i < 4096; i++) stapel[i] = 0xA5A5A5A5u; }
#endif
    __asm__ volatile("mv s2, sp\n mv sp, %0\n jalr %1\n mv sp, s2" : : "r"(stapel + 4096), "r"(voraus) : "s2", "ra", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7",
        "ft0", "ft1", "ft2", "ft3", "ft4", "ft5", "ft6", "ft7", "ft8", "ft9", "ft10", "ft11", "fa0", "fa1", "fa2", "fa3", "fa4", "fa5", "fa6", "fa7", "memory");
#ifdef MESSEN
    u32 n = 0; while (n < 4096 && stapel[n] == 0xA5A5A5A5u) n++; lese_z.stapel = (4096 - n) * 4;
#endif
}
#ifdef SD_US                                /* Pruefbau: Der Simulator liest ohne Zeitverlust und nie nebenher. Nachgebildet werden: SD_US Mikrosekunden bis zu den ersten Daten, 5 MB/s, das Umkopieren und der Dateicache des OS (128 Bloecke zu 32 KB) */
static u32 sd_t, sd_d, sd_ab, sd_n; static u8 *sd_z;
static void dreh(u32 d){ u32 t = plat_us(); while (plat_us() - t < d) lesen_nutzen(); }
static void sd_warten(u32 b){
#ifdef FEST
    extern u32 f_an; if (f_an) return;      /* die Uhr steht */
#endif
    static u32 da[128], alt[128], z; int k = 0; for (int i = 0; i < 128; i++) { if (da[i] == b + 1) { alt[i] = ++z; return; } if (alt[i] < alt[k]) k = i; } da[k] = b + 1; alt[k] = ++z; dreh(SD_US + 32768 / 5 + 2000); }
static int vl_start(u32 ab, u8 *z, u32 n){ sd_t = plat_us(); sd_d = SD_US + n / 5; sd_ab = ab; sd_n = n; sd_z = z; return 0; }
static int vl_poll(void){ if (plat_us() - sd_t < sd_d) return 0; fseek(rohf[0], (long)sd_ab, SEEK_SET); fertig(0, fread(sd_z, 1, sd_n, rohf[0]) == sd_n ? 0 : -1); dreh(4000); return 1; }
#else
static int vl_start(u32 ab, u8 *z, u32 n){ return of_file_read_async((int)slot, ab, z, n, fertig); }
static int vl_poll(void){ return of_file_async_poll(); }
#endif
/* laeuft noch etwas? Fertige Stuecke uebernehmen. Die Meldung kommt vom OS (fertig), die Abfrage hilft nur, falls sie ausbleibt */
static int vl_takt(int gleich){
    static u32 t0; if (vl_i < 0) return 0; if (!vl_da) { u32 t = plat_us(); if (gleich || t - t0 > 2000) { t0 = t; if (vl_poll()) vl_da = 1; } } if (!vl_da) return 1;
    if (vl_err < 0) { vl_nr[vl_i] = 0; if (++vl_fehler >= 3) vl_aus = 1; plat_log("Vorleser: Fehler %d\n", vl_err); } else vl_fehler = 0; vl_i = -1; return 0; }
/* Solange nebenher gelesen wird, nimmt das OS keinen anderen Zugriff an */
void lesen_ruhe(void){ u32 t = plat_us(); while (vl_takt(1)) if (plat_us() - t > 5000000) { vl_nr[vl_i] = 0; vl_i = -1; vl_aus = 1; } }
int lesen_frei(void){ return vl_i < 0 && !vl_aus; }
static u8 *vl_finde(u32 b){ for (int i = 0; i < VL_N; i++) if (vl_nr[i] == b + 1 && i != vl_i) { vl_alt[i] = ++vl_z; return vl[i]; } return 0; }
static void vl_hole(u32 b){
    if (vl_i >= 0 || b * VL_B >= gr[0]) return; int k = 0; for (int i = 1; i < VL_N; i++) if (vl_alt[i] < vl_alt[k]) k = i; u32 n = gr[0] - b * VL_B; if (n > VL_B) n = VL_B;
    vl_nr[k] = b + 1; vl_alt[k] = ++vl_z; vl_da = vl_err = 0; vl_i = k; vl_seit = plat_us(); if (vl_start(b * VL_B, vl[k], n) < 0) { vl_nr[k] = 0; vl_i = -1; } else lese_z.nebenher++; }      /* abgelehnt: spaeter noch einmal */
int roh_bereit(u32 ab, u32 n){
    static u32 was, seit; if (vl_aus) return 1; vl_takt(0); for (u32 b = ab / VL_B; b <= (ab + n - 1) / VL_B; b++) if (!vl_finde(b)) { u32 t = plat_us(); if (was != b + 1) was = b + 1, seit = t; if (t - seit > 400000) return 1; vl_hole(b); return 0; }
    was = 0; return 1; }
void roh_voraus(u32 ab, u32 ende){ if (vl_aus || vl_takt(0)) return; for (u32 b = ab / VL_B, k = 0; k < VL_WEIT && b * VL_B < ende; k++, b++) if (!vl_finde(b)) { vl_hole(b); return; } }
static int roh_lesen_(int was, u32 ab, void *p, u32 n){
    u8 *z = p; if (was == ABBILD) while (n) { u32 b = ab / VL_B, o = ab % VL_B, m = VL_B - o; if (m > n) m = n; if (vl_i >= 0 && vl_nr[vl_i] == b + 1) lesen_ruhe(); u8 *q = vl_finde(b); if (!q) break; memcpy(z, q + o, m); z += m; ab += m; n -= m; }
    if (!n) return 1; u32 tr = plat_us(); lesen_ruhe(); lese_z.selbst++; (void)tr;
#ifdef LESELOG                              /* Messbau: jeder Zugriff, auf den das Spiel warten muss */
    plat_log("SELBST %u ms: Datei %d, ab %u, %u Byte, Film %u, vorher gewartet %u ms, Haken %x\n", (unsigned)(tr / 1000), was, (unsigned)ab, (unsigned)n, (unsigned)r32(D(0x4781BD)), (unsigned)(plat_us() - tr) / 1000, (unsigned)cpu.ip);
#endif
#ifdef SD_US
    for (u32 b = ab >> 15; b <= (ab + n - 1) >> 15; b++) sd_warten(b | (u32)was << 24);
#endif
    FILE *f = rohf[was]; if (!f || fseek(f, (long)ab, SEEK_SET)) return 0; while (n) { size_t k = fread(z, 1, n, f); if (!k) return 0; z += k; n -= (u32)k; } return 1; }
int roh_lesen(int was, u32 ab, void *p, u32 n){ u32 t = plat_us(); wartet = 1; int r = roh_lesen_(was, ab, p, n); wartet = 0; jit_spuelen(); lese_z.us += plat_us() - t; return r; }
u32 roh_groesse(int was){ return gr[was]; }
int lesen_oeffnen(int was, const char *n){
    lesen_ruhe(); FILE *f = rohf[was] = fopen(n, "rb"); if (!f) return 0; gr[was] = fseek(f, 0, SEEK_END) ? 0 : (u32)ftell(f);
#ifndef SD_US
    if (was == ABBILD) vl_aus = of_file_slot_find(n, &slot) < 0 || of_file_async_max_read() < VL_B;
#else
    if (was == ABBILD) vl_aus = 0;
#endif
#ifdef OHNE_VORLESEN
    vl_aus = 1;
#endif
    return 1; }
