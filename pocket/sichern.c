/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sichern.c - Spielstaende und Einstellungen. Der Pocket legt die Sicherungsdatei beim Start in einen Speicherbereich und schreibt ihn beim Beenden auf die
 * Karte zurueck. Einmal war dort beim Start nichts Lesbares, obwohl die Datei auf der Karte in Ordnung war. Darum gilt nichts als gelesen oder geschrieben,
 * was nicht geprueft ist: Laden wird wiederholt und liest notfalls die Datei selbst von der Karte, spaetestens wenn das Spiel seine Spielstaende oeffnet oder etwas sichern will.
 * Schreiben wird zurueckgelesen und notfalls wiederholt.
 * Aufbau: "MRS1", Laenge, Inhalt (s. platte_sichern), dahinter seit 0.2.16 "PRUE", Pruefsumme und Sprachfassung; aeltere Fassungen lesen darueber hinweg */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "of.h"
#include "../src/dos.h"
#include "../src/platte.h"
#include "lesen.h"
#include "sichern.h"
#define MAGIC 0x3153524Du
#define PRUE  0x45555250u
#define SAV_MAX 0x3F000u                    /* Inhalt hoechstens */
#define PLATZ 0x40000u                      /* so gross meldet das OS eine Sicherung, zu der es keine Dateigroesse kennt */
#define ANHANG 12u
static u8 sav[SAV_MAX + 8 + ANHANG] __attribute__((aligned(64))); static char name[48] = "/megarace2.sav"; static u32 fassung; static int offen; static u32 offen_seit;
void sichern_name(const char *n){ snprintf(name, sizeof name, "%s", n); size_t l = strlen(n); if (l >= 8) memcpy(&fassung, n + l - 7, 3); }
static u32 wort(u32 o){ u32 v; memcpy(&v, sav + o, 4); return v; }
static void setze(u32 o, u32 v){ memcpy(sav + o, &v, 4); }
static u32 summe(u32 n){ u32 c = ~fassung; for (u32 i = 0; i < n; i++) { c ^= sav[8 + i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }
/* Steht in sav (da Byte) eine heile Sicherung? Inhalt aelterer Fassungen: Laengen und Namen muessen genau aufgehen */
static int heil(u32 da){
    if (da < 8 || wort(0) != MAGIC) return 0; u32 n = wort(4), k = 0; if (n > SAV_MAX || n + 8 > da) return 0;
    if (n + 8 + ANHANG <= da && wort(n + 8) == PRUE) return wort(n + 16) == fassung && wort(n + 12) == summe(n);
    while (k < n) { if (k + 52 > n) return 0; u32 l = wort(8 + k); if (l > n - k - 52 || !sav[12 + k] || !memchr(sav + 12 + k, 0, 48)) return 0; k += (52 + l + 3) & ~3u; }
    return n > 0; }
/* aus dem Speicherbereich; gr = Dateigroesse laut OS */
static int aus_bereich(u32 *gr){
#ifdef SAV_FEHL                             /* Pruefbau: die ersten so vielen Versuche misslingen */
    static int v; int f = v++ < SAV_FEHL;
#else
    enum { f = 0 };
#endif
    lesen_ruhe(); FILE *d = fopen(name, "rb"); if (!d) return 0; *gr = fseek(d, 0, SEEK_END) ? 0 : (u32)ftell(d); rewind(d);
    u32 da = (u32)fread(sav, 1, 8, d); if (da == 8 && wort(0) == MAGIC && wort(4) <= SAV_MAX) da += (u32)fread(sav + 8, 1, wort(4) + ANHANG, d); fclose(d); return !f && heil(da); }
/* von der Karte, am Speicherbereich vorbei */
static volatile int k_da, k_err; static void k_fertig(int t, int r){ (void)t; k_err = r; k_da = 1; }
static int k_lesen(u32 slot, u32 ab, u32 n){      /* einen verlorenen Befehl gibt das OS nur auf, wenn der Zeitgeber laeuft (lesen.c); vorher nimmt es keinen weiteren an */
    u32 h = of_file_async_max_read(); if (!h) return 0; while (n) { u32 m = n < h ? n : h, t = plat_us(); k_da = k_err = 0; while (of_file_read_async((int)slot, ab, sav + ab, m, k_fertig) < 0) { if (plat_us() - t > 1000000) return 0; usleep(1000); }
        while (!k_da) { if (of_file_async_poll()) k_da = 1; if (plat_us() - t > 400000) lesen_retten(1); if (plat_us() - t > 8000000) break; } lesen_retten(0); if (!k_da || k_err < 0) return 0; ab += m; n -= m; } return 1; }
/* Die Laenge steht in der Datei; gr hilft nur, nicht ueber ihr Ende hinaus zu lesen */
static int k_ganz;                          /* die Karte liess sich lesen, ob der Inhalt heil ist oder nicht */
static int von_karte(u32 gr){ k_ganz = 0;
#ifdef KARTE_FEHL                           /* Pruefbau: die ersten so vielen Versuche misslingen */
    static int v; if (v++ < KARTE_FEHL) return 0;
#endif
    u32 slot = 0; if (of_file_slot_find(name + (name[0] == '/'), &slot) < 0) return 0; memset(sav, 0, 8); lesen_ruhe(); if (!k_lesen(slot, 0, 8)) return 0; if (wort(0) != MAGIC || wort(4) > SAV_MAX) { k_ganz = 1; return 0; }
    u32 n = wort(4) + 8, m = n + ANHANG; memset(sav + n, 0, ANHANG); if (gr >= n && gr < m) m = n; if (k_lesen(slot, 0, m)) { k_ganz = 1; if (heil(m)) return 1; if (m > n && wort(n) == PRUE) return 0; }
    return m > n && k_lesen(slot, 0, n) && (k_ganz = 1) && heil(n); }      /* aeltere Dateien enden vor dem Anhang */
static int fehlt;                           /* es gibt eine Datei, aber sie ist noch nicht gelesen */
static int versuch(u32 *gr, int karte){
    if (!karte) { if (!aus_bereich(gr)) return 0; platte_laden(sav + 8, wort(4)); fehlt = 0; plat_log("Sicherung geladen, Datei %u Byte\n", (unsigned)*gr); return 1; }
    if (!von_karte(*gr)) return 0; platte_laden(sav + 8, wort(4)); fehlt = 0; plat_log("Sicherung von der Karte geladen, Datei %u Byte\n", (unsigned)*gr);
    geschrieben(); return 1; }              /* der Speicherbereich ist nicht in Ordnung: gleich neu fuellen, sonst kaeme sein Inhalt beim Beenden auf die Karte */
void sichern_laden(void){
    u32 t = plat_us(), gr = 0; int k = 0; if (versuch(&gr, 0)) return;
    if (!gr || gr >= PLATZ) { if (!versuch(&gr, 1)) plat_log("Keine Sicherung vorhanden\n"); return; }      /* das OS kennt keine Datei: einmal auf der Karte nachsehen, danach nie wieder */
    fehlt = 1; while (plat_us() - t < 8000000) { usleep(30000); if (versuch(&gr, plat_us() - t > 500000 && k++ & 1)) return; }
    plat_log("Sicherung noch nicht lesbar, Datei %u Byte\n", (unsigned)gr); }
/* Das Spiel oeffnet seine Spielstaende oder will sichern, und es ist noch nichts gelesen. Bleibt es dabei, gilt weiter "fehlt", und geschrieben() wartet ab. Aufgegeben wird
 * erst, wenn die Karte lesbar, die Datei darauf aber beschaedigt ist, oder nach NACHHOLEN Anlaeufen */
#define NACHHOLEN 6
void sichern_nachholen(void){
    static int n_; if (!fehlt) return; u32 gr = 0; int kaputt = 0; for (int v = n_ ? 2 : 0; v < 3; v++) { if (versuch(&gr, 0) || versuch(&gr, 1)) return; kaputt += k_ganz; }
    if (!kaputt && ++n_ < NACHHOLEN) return; fehlt = 0;
    if (gr > 8) {               /* beschaedigte Datei: retten, was darin noch ganz ist */
        memset(sav, 0, sizeof sav); FILE *d = fopen(name, "rb"); u32 da = d ? (u32)fread(sav, 1, gr < sizeof sav ? gr : sizeof sav, d) : 0; if (d) fclose(d);
        if (da > 8 && wort(0) == MAGIC) { u32 n = wort(4); platte_laden(sav + 8, n < da - 8 ? n : da - 8); plat_log("Sicherung beschaedigt, Brauchbares uebernommen\n"); } } }
static int schreiben(u32 n){
#ifdef SAV_SCHREIBFEHL                      /* Pruefbau */
    static int v; if (v++ < SAV_SCHREIBFEHL) return 0;
#endif
    lesen_ruhe(); FILE *d = fopen(name, "wb"); if (!d) return 0; int ok = fwrite(sav, 1, n, d) == n; ok &= !fclose(d); if (!ok || !(d = fopen(name, "rb"))) return 0;
    u8 b[256]; u32 k = 0; while (ok && k < n) { u32 m = n - k < sizeof b ? n - k : (u32)sizeof b; ok = fread(b, 1, m, d) == m && !memcmp(b, sav + k, m); k += m; } fclose(d); return ok; }
void sichern_faellig(void){ offen = 1; offen_seit = plat_us(); }      /* sichern_takt holt es nach */
void geschrieben(void){
    sichern_nachholen();                    /* nie ueber Ungelesenes schreiben */
    if (fehlt) { sichern_faellig(); return; }
    u32 n = platte_sichern(sav + 8, SAV_MAX); setze(0, MAGIC); setze(4, n); setze(n + 8, PRUE); setze(n + 12, summe(n)); setze(n + 16, fassung); n += 8 + ANHANG;
    offen = 1; offen_seit = plat_us(); for (int v = 0; offen && v < 3; v++) if (schreiben(n)) offen = 0; plat_log("%s: %u Byte\n", offen ? "Sichern MISSLUNGEN" : "gesichert", (unsigned)n); }
void sichern_takt(void){ if (offen && plat_us() - offen_seit > 2000000) geschrieben(); }
