/* SPDX-License-Identifier: GPL-3.0-or-later */
/* bild.c - fertiges Bild ueber die Grafikeinheit zeigen: Sie kopiert, verdoppelt und wechselt das Bild selbst, die CPU rechnet derweil
 * weiter. Ausgabe mit 256 Farben: Menues 640x480, Rennen und Videos 640x400, auf Wunsch 640x480 (320 Spalten verdoppelt, 200 Zeilen auch). So steht jede Zeile des Spiels
 * gleich oft da, und die Bildfilter des Pocket vergroessern sie ganzzahlig. Den Platz fuer 640x400 gibt es nur im eigenen Bitstream (fpga/) */
#include "of.h"
typedef unsigned u32;
/* Solange das Menue des Pocket offen ist, arbeitet die Grafikeinheit nicht weiter. Das SDK haelt das Programm nach 50 Mio. Abfragen an (rund 10 s). Dauert das Warten
 * laenger als sonst je, fragt es darum nur noch jede Millisekunde, das reicht fuer Stunden */
static unsigned geduld; static __attribute__((noinline, cold)) void gedulden(void);
#define OF_GPU_WAIT_HOOK() do { if (__builtin_expect(++geduld > 1000000, 0)) gedulden(); } while (0)
#include "of_gpu.h"
#include "of_cache.h"
#include "of_video.h"
#ifdef BLITZPRUEF
#include "blitz.h"
#endif
#ifdef GPU_US
static unsigned kick[2];
#endif
static unsigned fertig[2];                   /* Marken des letzten und des vorletzten Bildes */
#ifndef BILDZEILEN
#define BILDZEILEN 0                         /* 0 = das System waehlt die Zeilenzahl selbst, sonst fest: 630 = 50 Hz, 525 = 60 Hz */
#endif
#define ZEILE_US(n) ((unsigned)(n) * 32500u >> 10)      /* 780 Punkte bei 24,576 MHz */
#ifdef BILDTEST
#include "bildtest.h"
static unsigned nummer;
#define NUMMER nummer
static void bildtakt(unsigned *n, unsigned *seit){ bt_bis(of_time_us()); *n = BILDTEST == 3 ? 0 : bt.n; *seit = BILDTEST == 3 ? 0 : bt.an; }
static void bild_holt(void){ nummer++; bt_holen(of_time_us()); }
#else
#define NUMMER 0
static void bildtakt(unsigned *n, unsigned *seit){ of_video_timing_t z = {0}; of_video_get_timing(&z); *n = z.vblank_count; *seit = (unsigned)z.last_vblank_us; }
static void bild_holt(void){}
#endif
static void gedulden(void){ const unsigned t = of_time_us(); while (of_time_us() - t < 1000) { } }
static void warte_gpu(unsigned m){
#if defined BILDTEST && defined GPU_US       /* im Simulator ist die Kopie sofort fertig */
    static unsigned l; if (m != l) { l = m; unsigned t = of_time_us(); of_gpu_kick(); while (of_time_us() - t < GPU_US) ; }
#endif
    of_gpu_wait(m); }
/* Eine Palette gilt ab dem naechsten Ruecklauf. Kommt vorher noch eine, legt das System sie erst danach auf, sie gilt also einen Ruecklauf spaeter */
static unsigned farben_frei;      /* ab diesem Ruecklauf ist der Weg fuer die naechste Palette frei */
#ifdef BLITZPRUEF
static int bz_mit;
#endif
static void farben_setzen(const unsigned *pal, unsigned nr){ (void)nr; unsigned n, seit; bildtakt(&n, &seit); farben_frei = (int)(n - farben_frei) >= 0 ? n + 1 : n + 2;
#ifdef BILDTEST
    bt_palette(nr, of_time_us());
#endif
#ifdef BLITZPRUEF
    bz_palette(pal, bz_mit ? "BP" : "P");
#endif
    of_video_palette_bulk(pal, 256); }
void gpu_palette(const unsigned *pal){ farben_setzen(pal, 0); }      /* Farbwechsel ohne neues Bild */
#ifdef BILD_ALT                              /* wie in 0.2.11, zum Vergleich: nimmt immer 60 Hz an */
static void abstand(void){}
static void sicherer_zeitpunkt(void){ for (unsigned t0 = of_time_us(); of_time_us() - t0 < 4000; ) { unsigned n, v; bildtakt(&n, &v); if (!v) return; unsigned p = (of_time_us() - v) % 16667u; if (p >= 1200 && p < 15800) return; } }
#else
/* Ein fertiges Bild uebernimmt die Hardware am Anfang des Ruecklaufs, in den ersten 18 Zeilen danach aber auch sofort. Eine Palette gilt dagegen immer erst
 * ab dem naechsten Ruecklauf. Kaeme beides in diesen 0,6 ms an oder laege der Ruecklauf genau dazwischen, stuende das neue Bild einen Durchgang lang mit den
 * alten Farben da: Im Rennen blitzte es hell auf. Darum hier warten, bis Bild und Palette sicher denselben Ruecklauf treffen.
 * Wie lang ein Durchgang ist, steht nicht fest: Am Dock sind es immer 525 Zeilen (60 Hz), in der Hand waehlt das System je nach Abstand der Bilder 514 bis 750 (61 bis
 * 42 Hz). Eine Abfrage dafuer gibt es nicht. Als sicher gilt die kleinste Schaetzung: gemessener Durchschnitt seit dem vorigen Bild, Bildabstand geteilt durch die Zahl der
 * Durchgaenge, die das System dafuer nimmt (die kleinste, bei der hoechstens 750 Zeilen herauskommen), nie unter 514 Zeilen */
static unsigned durchgang = ZEILE_US(514);
static void abstand(void){      /* bei jedem neuen Bild, bevor das System davon erfaehrt */
    static unsigned n0, v0, t0, bild_us, r0 = 1; unsigned n, v, t = of_time_us(), d = t - t0; bildtakt(&n, &v); t0 = t; if (d > 8333 && d < 200000) bild_us = d;
    unsigned m = n - n0 && n - n0 < 16 ? (v - v0) / (n - n0) : durchgang, a = bild_us, r = 1, c = n - n0; n0 = n; v0 = v; while (a > r * ZEILE_US(750)) r++; if (a) a /= r; else a = m;
#ifndef SCHUTZ_ALT
    if (c > r0 || d >= 200000) a = 0; r0 = r;      /* spaeter als erwartet: Bis zum naechsten Wechsel nimmt das System dann den kuerzesten Durchgang */
#endif
    durchgang = a < m ? a : m; if (durchgang < ZEILE_US(514)) durchgang = ZEILE_US(514); if (durchgang > ZEILE_US(750)) durchgang = ZEILE_US(750); }
static void sicherer_zeitpunkt(void){
    static unsigned steht; unsigned n, v, n0; bildtakt(&n0, &v); if (!v || n0 == steht) return;      /* das System zaehlt keine Bildwechsel, oder der Zaehler steht: nicht warten */
    for (unsigned t0 = of_time_us(); of_time_us() - t0 < 60000; ) { bildtakt(&n, &v); unsigned p = of_time_us() - v; if (p >= 1200 && p < durchgang - 900 && (int)(n - farben_frei) >= 0) {
#ifdef BILDTEST
        bt_rand(p, durchgang);
#endif
        return; } }
    bildtakt(&n, &v); if (n == n0) steht = n; }
#endif
/* Zeilenzahl der Ausgabe wechseln: Das System leert dabei alle drei Bildspeicher. Erst wenn wirklich ein Bild der anderen Art kommt; kurze Moduswechsel ohne Bild stoeren so nicht */
static int zeilen = 480, gezeigt = -1;
/* Einstellung "Races and videos" im Core-Menue des Pocket (interact.json, Adresse 0xF700000C): Bit 0 = 480 statt 400 Zeilen; ab Bit 4 die Cheats, s. dos.h; Bits 20 und 21 das Maustempo. of_interact_get taugt dafuer
 * nicht: Es liest einen Bereich im SDRAM, den dieser Bitstream nicht aus dem Menue beschreibt. Das Register ist im OS fuer das Maustempo gedacht, das hier niemand auswertet */
#ifndef EINST_ZEILEN                         /* der aeltere Simulator mit Sicherung kennt das Register nicht: -DEINST_ZEILEN=0 */
#define EINST_ZEILEN (*(volatile unsigned *)0x4000006C)
#define ANALOG_AN (*(volatile unsigned *)0x40000080 >> 15 & 1)      /* "Enable Analogizer" */
#endif
#ifndef ANALOG_AN
#define ANALOG_AN 0
#endif
unsigned einstellung(void){ return EINST_ZEILEN; }
static int umschalten(int h, unsigned marke){
    int n = h == 480 || EINST_ZEILEN & 1 || ANALOG_AN ? 480 : 400;      /* Roehrenbildschirm: 480 Zeilen gehen glatt in 240 je Halbbild auf */
    if (n == zeilen) return 0; of_gpu_wait(marke);
    of_video_mode_t m = { .width = 640, .height = (uint16_t)n, .stride = 640, .color_mode = OF_VIDEO_MODE_8BIT }; if (of_video_set_mode(&m)) return 0; zeilen = n;
#ifdef BLITZPRUEF
    bz_leer();
#endif
    return 1; }
/* Zeilen von bis mitte des Bildes stehen nicht bei q, sondern ab d, die von mitte bis bis ab d2 */
void gpu_zeigen(const unsigned char *q, int b, int h, const unsigned char *d, int von, int mitte, const unsigned char *d2, int bis, const unsigned *pal){
    static int platz = -1; static unsigned marke; static int da; if (!da) of_gpu_init(), da = 1; if (umschalten(h, marke)) platz = -1;
    abstand(); bild_holt();
#if BILDZEILEN
    { static unsigned z; if (!(z++ & 63)) of_video_set_refresh_vtotal(BILDZEILEN); }      /* immer derselbe Wert. Wiederholt, weil das System ihn am Dock auf 525 kuerzt und so behaelt */
#endif
    platz = of_video_acquire_next(platz, marke); unsigned char *z = of_video_buffer_addr(platz); if (d) { of_cache_flush_range((void *)(uintptr_t)q, (uint32_t)(b * von)); of_cache_flush_range((void *)(uintptr_t)d, (uint32_t)(b * (mitte - von))); if (bis > mitte) of_cache_flush_range((void *)(uintptr_t)d2, (uint32_t)(b * (bis - mitte))); of_cache_flush_range((void *)(uintptr_t)(q + b * bis), (uint32_t)(b * (h - bis))); d -= b * von; d2 -= b * mitte; } else { of_cache_flush_range((void *)(uintptr_t)q, (uint32_t)(b * h)); von = mitte = bis = 0; }
    GPU_TEX_FLUSH = 1;
    /* je Zeile ein Stueck, bei 640 Spalten zwei zu 320: die Quelle darf hoechstens 512 breit sein */
    unsigned schritt = (unsigned)h * 65536 / (unsigned)zeilen, a = 0; int m = b == 640 ? 2 : 1, n = 640 / m;
    for (int y = 0; y < zeilen * m; y += 4) { _gpu_stream_reserve_words(5 + 28); u32 *p = _gpu_ring_claim(); p[0] = (u32)GPU_CMD_DRAW_PARAM_SPAN_LIST << 24 | (4 + 28); p[1] = 4u << 28; p[2] = 256; p[3] = 511; p[4] = 1; p += 5;
        for (int i = 0; i < 4; i++, p += 7, z += n) { int x = (y + i) & (m - 1), zl = (int)(a >> 16); const unsigned char *f = zl < von || zl >= bis ? q : zl < mitte ? d : d2; p[0] = (u32)(uintptr_t)z; p[1] = (u32)(uintptr_t)f + (u32)zl * (u32)b + (u32)(x * n); p[2] = (u32)n; p[3] = p[4] = 0; p[5] = m == 2 ? 65536 : 32768; p[6] = 0; if (x == m - 1) a += schritt; } _gpu_ring_commit(5 + 28); }
    gezeigt = platz; fertig[1] = fertig[0]; fertig[0] = of_gpu_fence();
#ifdef BLITZPRUEF
    bz_bild(q, b, h, d, von, mitte, d2, bis);
#endif
    if (pal) { of_gpu_kick(); warte_gpu(fertig[0]); sicherer_zeitpunkt(); }
    geduld = 0; marke = of_gpu_flip_to(platz); of_gpu_kick(); if (pal) of_gpu_wait(marke);
#ifdef BILDTEST
    { unsigned t = of_time_us(); bt_melden(nummer, t, pal != 0); bt_zeigen(nummer, t + (pal ? 0 : GPU_US)); }
#endif
#ifdef BLITZPRUEF
    memcpy(bz_h, bz_h2, sizeof bz_h); bz_n = bz_n2; if (!pal) bz_melden("B"); bz_mit = 1;
#endif
    if (pal) farben_setzen(pal, NUMMER);
#ifdef BLITZPRUEF
    bz_mit = 0;
#endif
#ifdef GPU_US                               /* Pruefbau: Der Simulator kennt die Dauer der Kopie nicht, hier wird sie angenommen */
    kick[1] = kick[0]; kick[0] = of_time_us();
#endif
}
/* das zuletzt gezeigte Menuebild (640 x 480, unveraendert uebernommen) aus dem Bildspeicher des Systems zurueckholen */
void gpu_bild_holen(unsigned char *z){ if (gezeigt < 0 || zeilen != 480) return; of_gpu_wait(fertig[0]); unsigned char *q = of_video_buffer_addr(gezeigt); of_cache_inval_range(q, 640 * 480); __builtin_memcpy(z, q, 640 * 480); }
/* warten, bis die Grafikeinheit das letzte (0) oder das vorletzte Bild (1) gelesen hat */
void gpu_gelesen(int v){
#ifdef GPU_US
    while (of_time_us() - kick[v] < GPU_US) ;
#endif
    of_gpu_wait(fertig[v]); }
