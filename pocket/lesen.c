/* SPDX-License-Identifier: GPL-3.0-or-later */
/* lesen.c - Lesen von der Speicherkarte. Jeder Lesebefehl an den Pocket braucht viele Millisekunden, bis Daten kommen, und das OS haelt das Programm so lange
 * an. Der Streckenfilm braucht im Mittel 340 KB je Sekunde. Darum holt der Vorleser die naechsten Stuecke des CD-Abbilds nebenher (of_file_read_async), waehrend
 * das Spiel weiterlaeuft.
 * Am Geraet geht gelegentlich ein Lesebefehl verloren: Er wird nie fertig, und solange das OS ihn nicht aufgibt, lehnt es jeden anderen Zugriff ab. Bis 0.2.19 fand das Spiel dann keine
 * Dateien mehr und brach ab. Aufgegeben wird ein Befehl nach zwei Sekunden, gezaehlt aber nur, solange der Zeitgeber laeuft. Darum hat jeder Befehl eine Frist (VL_FRIST); ist sie vorbei, wird
 * der Zeitgeber eingeschaltet, bis der Befehl fertig oder aufgegeben ist, und dann noch einmal gelesen. Ein gewoehnliches fread wartet in diesem Fall minutenlang; es kommt nur noch
 * zum Zug, wenn es auf dem anderen Weg gar nicht geht */
#include <stdio.h>
#include <string.h>
#include "of.h"
#include "of_video.h"
#include "../src/dos.h"
#include "../src/platte.h"
#include "lesen.h"
#include "../src/jit.h"
#define VL_B 65536u                         /* Stueck: das Groesste, was das OS auf einmal nimmt */
#ifndef VL_N
#define VL_N 16
#endif
#define VL_FRIST 400000u                     /* so lange darf ein Befehl dauern, bevor er als verloren gilt */
#define VL_GEDULD 30000000u                 /* so lange wird insgesamt wiederholt */
#define VL_WEIT 4u                          /* so viele Stuecke im Voraus */
static u8 vl[VL_N][VL_B] __attribute__((aligned(64))); static u32 vl_nr[VL_N], vl_alt[VL_N], vl_z;      /* Nummer des Stuecks + 1, 0 = leer; zuletzt gebraucht */
static int vl_i = -1, vl_aus = 1, vl_retten; static u32 slot[2], vl_seit; static volatile int vl_da, vl_err; static FILE *rohf[2]; static u32 gr[2]; struct lese_zahlen lese_z;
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
static u32 sd_t, sd_d, sd_ab, sd_n; static int sd_was; static u8 *sd_z;
static void dreh(u32 d){ u32 t = plat_us(); while (plat_us() - t < d) lesen_nutzen(); }
static void sd_warten(u32 b){
#ifdef FEST
    extern u32 f_an; if (f_an) return;      /* die Uhr steht */
#endif
    static u32 da[128], alt[128], z; int k = 0; for (int i = 0; i < 128; i++) { if (da[i] == b + 1) { alt[i] = ++z; return; } if (alt[i] < alt[k]) k = i; } da[k] = b + 1; alt[k] = ++z; dreh(SD_US + 32768 / 5 + 2000); }
#ifdef VERLOREN                             /* Pruefbau: Jeder soundsovielte Lesebefehl geht verloren, wie es am Geraet vorkommt: Er wird nie fertig, und bis das OS ihn aufgibt, lehnt es alles andere ab */
static int sd_weg;
#endif
static int vl_start(int was, u32 ab, u8 *z, u32 n){
#ifdef VERLOREN
    static u32 k; if (++k % VERLOREN == 0) sd_weg = 1, plat_log("[%u ms] LESEBEFEHL VERLOREN\n", (unsigned)(plat_us() / 1000));
#endif
    sd_t = plat_us(); sd_d = SD_US + n / 5; sd_was = was; sd_ab = ab; sd_n = n; sd_z = z; return 0; }
static int vl_poll(void){
#ifdef VERLOREN
    if (sd_weg) { if (!vl_retten || plat_us() - vl_seit < VL_FRIST + 2000000) return 0; sd_weg = 0; fertig(0, -2); return 1; }
#endif
    if (plat_us() - sd_t < sd_d) return 0; fseek(rohf[sd_was], (long)sd_ab, SEEK_SET); fertig(0, fread(sd_z, 1, sd_n, rohf[sd_was]) == sd_n ? 0 : -1); dreh(4000); return 1; }
#else
static int vl_start(int was, u32 ab, u8 *z, u32 n){ return of_file_read_async(slot[was], ab, z, n, fertig); }
static int vl_poll(void){ return of_file_async_poll(); }
#endif
/* Der Zeitgeber laeuft sonst nur beim Schlafen (main.c), und nie, solange nebenher gelesen wird */
static void leer(void){}
static void retten(int an){ if (vl_retten == an) return; vl_retten = an; if (an) { lese_z.verloren++; plat_log("Lesebefehl haengt\n"); of_timer_set_callback(leer, 1000); } else of_timer_stop(); }
void lesen_retten(int an){ retten(an); }     /* fuer sichern.c, das selbst liest; vorher lesen_ruhe() */
/* laeuft noch etwas? Fertige Stuecke uebernehmen. Die Meldung kommt vom OS (fertig), die Abfrage hilft nur, falls sie ausbleibt */
static int vl_takt(int gleich){
    static u32 t0; if (vl_i < 0) return 0; u32 t = plat_us(); if (!vl_da && (gleich || t - t0 > 2000)) { t0 = t; if (vl_poll()) vl_da = 1; } if (!vl_da) { if (t - vl_seit > VL_FRIST) retten(1); return 1; }
    retten(0); if (vl_err < 0) { vl_nr[vl_i] = 0; plat_log("Vorleser: Fehler %d\n", vl_err); } vl_i = -1; return 0; }
/* Uhr fuer die langen Fristen. Ist das Menue des Pocket offen, zaehlt sie nicht weiter: Entweder steht das Programm (Luecke), oder es laeuft und nur die Bildwechsel (vblank_count)
 * bleiben aus. Nachgesehen wird alle 100 ms; hat sich der Zaehler noch nie bewegt, sagt er nichts */
static u32 wach_us(void){
    static u32 vor, weg, wann, n; static int lebt, steht; const u32 t = plat_us(), d = t - vor; vor = t;
    if (t - wann >= 100000) { of_video_timing_t v; of_video_get_timing(&v); if (v.vblank_count != n) lebt = 1, steht = 0; else steht = lebt; n = v.vblank_count; wann = t; }
    if (steht || d > 1000000) weg += d; return t - weg; }
/* Solange nebenher gelesen wird, nimmt das OS keinen anderen Zugriff an */
void lesen_ruhe(void){ u32 t = wach_us(); while (vl_takt(1)) if (wach_us() - t > 5000000) return; }
int lesen_frei(void){ return vl_i < 0; }
/* Stuecke zaehlen im Archiv ab ARCHIV_AB */
#define ARCHIV_AB 0x100000u
static u8 *vl_finde(u32 b){ for (int i = 0; i < VL_N; i++) if (vl_nr[i] == b + 1 && i != vl_i) { vl_alt[i] = ++vl_z; return vl[i]; } return 0; }
static void vl_hole(u32 b){
    int was = b >= ARCHIV_AB ? ARCHIV : ABBILD; u32 ab = (b & (ARCHIV_AB - 1)) * VL_B; if (vl_i >= 0 || ab >= gr[was]) return; int k = 0; for (int i = 1; i < VL_N; i++) if (vl_alt[i] < vl_alt[k]) k = i; u32 n = gr[was] - ab; if (n > VL_B) n = VL_B;
    vl_nr[k] = b + 1; vl_alt[k] = ++vl_z; vl_da = vl_err = 0; vl_i = k; vl_seit = plat_us(); if (vl_start(was, ab, vl[k], n) < 0) { vl_nr[k] = 0; vl_alt[k] = 0; vl_i = -1; } else lese_z.nebenher++; }      /* abgelehnt: spaeter noch einmal */
int roh_bereit(u32 ab, u32 n){
    static u32 was, seit; if (vl_aus) return 1; vl_takt(0); for (u32 b = ab / VL_B; b <= (ab + n - 1) / VL_B; b++) if (!vl_finde(b)) { u32 t = plat_us(); if (was != b + 1) was = b + 1, seit = t; (void)seit; vl_hole(b); return 0; }
    was = 0; return 1; }
void roh_voraus(u32 ab, u32 ende){ if (vl_aus || vl_takt(0)) return; for (u32 b = ab / VL_B, k = 0; k < VL_WEIT && b * VL_B < ende; k++, b++) if (!vl_finde(b)) { vl_hole(b); return; } }
/* auf ein Stueck warten, notfalls mehrmals anfordern; 0 = nicht zu bekommen */
static u8 *vl_warte(u32 b){ u32 t = wach_us(); u8 *q; while (!(q = vl_finde(b))) { if (vl_i < 0) vl_hole(b); else if (!vl_takt(1)) continue; lesen_nutzen(); if (wach_us() - t > VL_GEDULD) return 0; } return q; }
static int roh_lesen_(int was, u32 ab, void *p, u32 n){
    u8 *z = p; if (!n) return 1; if (ab >= gr[was] || n > gr[was] - ab) return 0; int selbst = 0;
    if (!vl_aus) while (n) { u32 b = ab / VL_B + (was == ARCHIV ? ARCHIV_AB : 0), o = ab % VL_B, m = VL_B - o; if (m > n) m = n; u8 *q = vl_finde(b);
        if (!q) { if (!selbst++) lese_z.selbst++;
#ifdef LESELOG                              /* Messbau: jeder Zugriff, auf den das Spiel warten muss */
            u32 tr = plat_us();
#endif
            q = vl_warte(b);
#ifdef LESELOG
            plat_log("SELBST %u ms: Datei %d, ab %u, %u Byte, Film %u, gewartet %u ms, Haken %x\n", (unsigned)(tr / 1000), was, (unsigned)ab, (unsigned)n, (unsigned)r32(D(0x4781BD)), (unsigned)(plat_us() - tr) / 1000, (unsigned)cpu.ip);
#endif
            if (!q) break; }
        memcpy(z, q + o, m); z += m; ab += m; n -= m; }
    if (!n) return 1; lesen_ruhe();
#ifdef VERLOREN
    if (sd_weg) return 0;
#endif
#ifdef SD_US
    for (u32 b = ab >> 15; b <= (ab + n - 1) >> 15; b++) sd_warten(b | (u32)was << 24);
#endif
    FILE *f = rohf[was]; for (int v = 0; f && v < 5; v++) { clearerr(f); if (fseek(f, (long)ab, SEEK_SET)) continue; while (n) { size_t k = fread(z, 1, n, f); if (!k) break; z += k; ab += (u32)k; n -= (u32)k; } if (!n) return 1; } return 0; }
int roh_lesen(int was, u32 ab, void *p, u32 n){ u32 t = plat_us();
#ifdef LESESPUR                             /* Messbau: jeder Zugriff mit Beginn und Ende, um Leseverfahren nachzurechnen */
    printf("R %u %d %u %u\n", (unsigned)t, was, (unsigned)ab, (unsigned)n);
#endif
    wartet = 1; int r = roh_lesen_(was, ab, p, n); wartet = 0; jit_spuelen(); lese_z.us += plat_us() - t;
#ifdef LESESPUR
    printf("E %u\n", (unsigned)plat_us());
#endif
    return r; }
u32 roh_groesse(int was){ return gr[was]; }
int lesen_oeffnen(int was, const char *n){
    static int nur_fread; lesen_ruhe(); FILE *f = rohf[was] = fopen(n, "rb"); if (!f) return 0; gr[was] = fseek(f, 0, SEEK_END) ? 0 : (u32)ftell(f);
#ifndef SD_US
    if (of_file_slot_find(n, &slot[was]) < 0 || of_file_async_max_read() < VL_B) nur_fread = 1;
#endif
    vl_aus = nur_fread;
#ifdef OHNE_VORLESEN
    vl_aus = 1;
#endif
    return 1; }
