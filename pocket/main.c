/* SPDX-License-Identifier: GPL-3.0-or-later */
/* main.c - Programm fuer den Analogue Pocket: Bild, Ton, Knoepfe, Speichern */
#include "of.h"
#include "../src/dos.h"
#include "../src/jit.h"
#include "../src/platte.h"
#include "lesen.h"
#include "sichern.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <unistd.h>
#define VERSION "1.0.2"
static u8 gast[GAST_ALLES] __attribute__((aligned(4096))), bildspeicher[VRAM_GROSS] __attribute__((aligned(64)));
#ifdef FEST
u32 plat_us(void);
#else
#ifndef UHR_AB                               /* Pruefbau: Uhr mit Vorsprung, um den Ueberlauf nach 71,6 Minuten zu pruefen */
#define UHR_AB 0u
#endif
u32 plat_us(void){ return of_time_us() + UHR_AB; }
#endif
/* ---- Strom sparen: Wartet das Spiel nur auf den naechsten Takt, schlaeft der Prozessor (wfi), bis ihn der Zeitgeber nach einer Millisekunde weckt.
 * Der Zeitgeber laeuft nur, solange geschlafen wird, und nie, waehrend nebenher von der Karte gelesen wird: Ist er an, kopiert das OS fertig Gelesenes erst
 * mit seinen naechsten Schlaegen um, und ohne ihn kaeme die Kopie dann nie an */
static u32 schlaf_us;
static void wecker(void){}
static int schlafen(void){
#ifdef FEST
    return 0;
#endif
    if (jit_voraus(hw_frei_us() > 3000 ? 2000 : 700)) { jit_spuelen(); return 1; } jit_spuelen();      /* erst uebersetzen, was bald gebraucht werden kann */
    static int verschlafen; if (verschlafen > 2 || !lesen_frei()) return 0; u32 t = plat_us();
#if defined KNOEPFE || defined SKRIPT       /* der Simulator kann nicht schlafen: gleich lang warten */
    while (plat_us() - t < 1010) {}
#else
    of_timer_set_callback(wecker, 1000); __asm__ volatile("wfi" ::: "memory"); of_timer_stop();
#endif
    t = plat_us() - t; schlaf_us += t; if (t > 3000) verschlafen++; return 1; }      /* kaeme das Wecken zu spaet: kuenftig wieder wach warten */
/* Schleifen des Spiels, die nichts tun, als den Taktzaehler zu lesen */
static int wartet_nur(u32 ip){ static const u32 S[][2] = { { 0x412149, 8 }, { 0x411245, 16 }, { 0x41168D, 13 }, { 0x40EE5A, 11 }, { 0x41328C, 8 }, { 0x4037F1, 15 }, { 0x40A62A, 13 }, { 0x40B288, 13 } };
    for (unsigned i = 0; i < sizeof S / sizeof *S; i++) if (ip - S[i][0] < S[i][1]) return 1; return 0; }
#ifdef FEST
#include "fest.h"
void plat_pause(u32 us){ if (f_an) { f_uhr += us; ton_takt(); } else { u32 t = plat_us(); while (plat_us() - t < us) ton_takt(); } }
#else
void plat_pause(u32 us){ u32 t = plat_us(), d; while ((d = plat_us() - t) < us) { ton_takt(); if (us - d >= 950) schlafen(); } }
#endif
void hw_warten(void){ cpu.left = -1; }          /* wartet auf eine Taste: zurueck in den Hauptlauf, der sie liefert */
void plat_log(const char *f, ...){
#ifdef PROTOKOLL
    va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout);
#else
    (void)f;
#endif
}
void gpu_palette(const unsigned *pal);
/* Die Textanzeige benutzt dieselbe Palette wie das Spiel. Hat es gerade auf Schwarz geblendet, waere die Meldung unsichtbar */
static void halt(const char *t){ static const unsigned F[16] = { 0, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA, 0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF }; static unsigned p[256];
    for (int i = 0; i < 256; i++) p[i] = F[i < 16 ? i : 15]; of_video_set_display_mode(OF_DISPLAY_TERMINAL); gpu_palette(p); printf("\033[2J\033[H\n%s\n", t); fflush(stdout); for (;;) usleep(100000); }
void plat_ende(int c){ static char t[200]; snprintf(t, sizeof t, "  MegaRace 2 core " VERSION " - the emulator stopped (%d) at %x.\n\n  Please quit the core and start it again.", c, (unsigned)cpu.ip); halt(t); }

/* ---- Ton: Die Hardware spielt mit der Abtastrate des Spiels (22050 Hz) und rechnet selbst auf 48 kHz um; hier entstehen nur Paare zu 16 Bit */
static int ring;
void plat_ton(const u8 *p, u32 n, u32 rate, int fmt){
    static u32 takt; static s16 leer[1024], w[1024], z[1026], l0, r0; if (rate != takt) { takt = rate; of_audio_stream_open((int)rate); }
    int belegt = ring - of_audio_free(), d = 0; if (belegt < (int)rate / 240) of_audio_write(leer, 512), of_audio_write(leer, 512);
    else if (belegt > (int)rate / 8) d = -1; else if (belegt < (int)rate / 32) d = 1;      /* Vorrat zwischen 30 und 125 ms halten: Spieluhr und Tonuhr laufen nie ganz gleich */
    for (; n; d = 0) { u32 c = n > 512 ? 512 : n; const s16 *q = (const s16 *)(const void *)p;
        if (fmt != 3) { for (u32 i = 0; i < c; i++) { if (fmt & 2) w[2 * i] = w[2 * i + 1] = q[i]; else if (fmt & 1) w[2 * i] = (s16)((p[2 * i] - 128) * 256), w[2 * i + 1] = (s16)((p[2 * i + 1] - 128) * 256); else w[2 * i] = w[2 * i + 1] = (s16)((p[i] - 128) * 256); } q = w; }
        if (!d) of_audio_write(q, (int)c); else {      /* ein Paar mehr oder weniger: das Stueck unmerklich dehnen oder stauchen */
            u32 m = c + (u32)d, s = (c << 15) / m, h = 0; for (u32 i = 0; i < m; i++) { h = i + 1 == m ? c << 15 : h + s; u32 k = (h - 1) >> 15; s32 g = (s32)(h - (k << 15)), a = k ? q[2 * k - 2] : l0, b = k ? q[2 * k - 1] : r0; z[2 * i] = (s16)(a + ((q[2 * k] - a) * g >> 15)); z[2 * i + 1] = (s16)(b + ((q[2 * k + 1] - b) * g >> 15)); } of_audio_write(z, (int)m); }
        l0 = q[2 * c - 2]; r0 = q[2 * c - 1]; p += c << ((fmt & 1) + (fmt >> 1)); n -= c; } }
static void beim_lesen(void){ ton_takt(); lesen_nutzen(); }         /* das OS ruft das, waehrend es auf die Karte wartet */

/* ---- Spieldaten */
static const char SPRACHE[][8] = { "-de", "-en", "-fr", "" };
/* Das OS kennt nur die Dateien, die der im Startmenue gewaehlte Eintrag nennt */
static void oeffnen(void){ char n[48]; int da = 0; for (unsigned i = 0; i < sizeof SPRACHE / sizeof *SPRACHE; i++) { for (int k = 0; k < 2; k++) { snprintf(n, sizeof n, "megarace2%s.%s", SPRACHE[i], k ? "zip" : "gog"); da |= lesen_oeffnen(k, n); } if (da) { snprintf(n, sizeof n, "/megarace2%s.sav", SPRACHE[i]); sichern_name(n); return; } } }

/* ---- Bild: Menues 640x480; Videos und Rennen 320x400, verdoppelt und auf 480 Zeilen verteilt */
void gpu_zeigen(const u8 *q, int b, int h, const u8 *d, int von, int mitte, const u8 *d2, int bis, const unsigned *pal); void gpu_gelesen(int vorletztes); void gpu_palette(const unsigned *pal);        /* bild.c */
void gpu_bild_holen(unsigned char *z); unsigned einstellung(void);
static const unsigned *farben(void){ static unsigned p[256]; dac_neu = 0; for (int i = 0; i < 256; i++) { const u8 *d = dac + 3 * i; p[i] = (u32)(d[0] << 2 | d[0] >> 4) << 16 | (u32)(d[1] << 2 | d[1] >> 4) << 8 | (u32)(d[2] << 2 | d[2] >> 4); } return p; }
static void palette(void){ gpu_palette(farben()); }
#ifdef MESSEN
static u32 warte_us, fertig_us;      /* fertig_us: seit wann das Spiel auf den Bildtakt wartet, 0 = noch nicht */
#endif
static int menue_liest;                     /* die Grafikeinheit liest das Menuebild direkt aus dem Speicher des Spiels */
static void zeigen(void){
#ifdef PROTOKOLL
    { static u32 l; u32 t = plat_us(); if (l && t - l > 75000) plat_log("[%u ms] LUECKE %u ms\n", (unsigned)(t / 1000), (unsigned)((t - l) / 1000)); l = t; }
#endif
    sichern_takt(); static u32 schirm = ~0u;                /* Seite, die zuletzt gezeigt wurde */
    vesa_banken();
#if (defined SKRIPT || defined KNOEPFE) && !defined PAL_ECHT       /* der Simulator legt Bilder beim Umschalten ab */
    if (dac_neu) palette();
#endif
    if (bild_veraltet() && bild_start == schirm) { if (dac_neu) palette(); return; }      /* die Seite steht noch unveraendert auf dem Schirm */
    if (bild_veraltet()) plat_log("Bild VERALTET %x\n", (unsigned)bild_start);
#ifdef BILDLOG                              /* Messbau: je Bild uebergeben um, mit Farben, Modus, verlangter Abstand (51200 je Sekunde), Beginn laut Spiel und der dabei angerechnete Rueckstand */
    printf("B %u %d %x %u %u %u %u\n", (unsigned)plat_us(), dac_neu, (unsigned)bild_modus, (unsigned)r32(D(0x4A37D0)), (unsigned)beginn_us, (unsigned)beginn_d, (unsigned)r32(D(0x4781BD)));
#ifdef MESSEN
    { static u32 l; u32 t = plat_us(); printf("W %u %u\n", (unsigned)(t - l), fertig_us ? (unsigned)(t - fertig_us) : 0); l = t; fertig_us = 0; }      /* Abstand zum vorigen Bild, davon auf den Bildtakt gewartet */
#endif
#endif
    schirm = bild_start; const unsigned *pal = dac_neu ? farben() : 0;      /* Bild und Palette gelten ab demselben Ruecklauf, s. bild.c */
    if (bild.offen && bild.z - bild_start < 128000) { u32 von = (bild.z - bild_start) / 320, m = von + bild.n / 320; bild.gezeigt = 1; gpu_zeigen(vram + bild_start, bild_b, bild_h, gm + bild.s, (int)von, (int)m, gm + bild.s2, (int)(m + bild.n2 / 320), pal); }
    else if (ganz_stand == 1) { gpu_zeigen(gm + ganz_q, 640, 480, 0, 0, 0, 0, 0, pal); ganz_stand = 2; menue_liest = 1; }
    else { ganz_fest(); gpu_zeigen(vram + bild_start, bild_b, bild_h, 0, 0, 0, 0, 0, pal); }
    bild_zahl++; }

/* ---- Knoepfe: im Menue Zeiger, in Rennen und Videos Tasten */
enum { T_ESC = 1, T_RET = 0x1C, T_TAB = 0x0F, T_UMSCH = 0x36, T_LEER = 0x39, T_HOCH = 0x148, T_RUNTER = 0x150, T_LINKS = 0x14B, T_RECHTS = 0x14D };
static const struct { u32 b; int t; } kr[] = { { OF_BTN_LEFT, T_LINKS }, { OF_BTN_RIGHT, T_RECHTS }, { OF_BTN_UP, T_HOCH }, { OF_BTN_DOWN, T_RUNTER }, { OF_BTN_A, T_HOCH }, { OF_BTN_B, T_RUNTER }, { OF_BTN_R1, T_LEER }, { OF_BTN_L1, T_RET }, { OF_BTN_X, T_TAB }, { OF_BTN_Y, T_UMSCH }, { OF_BTN_START, T_ESC }, { OF_BTN_SELECT, T_RET } },
    km[] = { { OF_BTN_B, T_ESC }, { OF_BTN_START, T_ESC }, { OF_BTN_SELECT, T_RET } };
#ifdef KNOEPFE                              /* Pruefbau: Knoepfe aus tasten.txt (ms:Maske,...) statt vom Geraet */
#define of_input_state(i, s) ((s)->buttons = knoepfe())
static u32 knoepfe(void){ static char b[16000]; static const char *t; static u32 k; if (!t) { FILE *f = fopen("tasten.txt", "rb"); if (f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); } t = b; }
    while (*t && (u32)atoi(t) <= of_time_us() / 1000) { const char *q = strchr(t, ':'); if (!q) break; k = (u32)strtoul(q + 1, (char **)&q, 0); t = *q == ',' ? q + 1 : ""; } return k; }
/* USB-Tastatur und -Maus am Dock: usb.txt (ms:HID-Nummer hex:an,... ; ab 0xE0 Umschalttasten, 0x200 bis 0x202 Maustasten, 0x300/0x301 waagrechte/senkrechte Bewegung) */
static of_keyboard_state_t usb_t; static of_mouse_state_t usb_m;
static void usb_fest(void){ static char b[16000]; static const char *t; if (!t) { FILE *f = fopen("usb.txt", "rb"); if (f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); usb_t.present = usb_m.present = b[0] != 0; } t = b; }
    while (*t && (u32)atoi(t) <= of_time_us() / 1000) { unsigned z, k; int a; if (sscanf(t, "%u:%x:%d", &z, &k, &a) == 3) { if (k == 0x300) usb_m.dx += a; else if (k == 0x301) usb_m.dy += a; else if (k >= 0x200) usb_m.buttons_pressed |= (uint16_t)((unsigned)!!a << (k & 7)), usb_m.buttons = (uint16_t)((usb_m.buttons & ~(1u << (k & 7))) | (unsigned)!!a << (k & 7)); else if (k >= 0xE0) usb_t.modifiers = (uint16_t)((usb_t.modifiers & ~(1u << (k & 7))) | (unsigned)!!a << (k & 7)); else usb_t.keys[k >> 5] = (usb_t.keys[k >> 5] & ~(1u << (k & 31))) | (unsigned)!!a << (k & 31); } t = strchr(t, ','); t = t ? t + 1 : ""; } }
#define of_input_keyboard_state(s) (usb_fest(), *(s) = usb_t)
#define of_input_mouse_state(s) (*(s) = usb_m, usb_m.dx = usb_m.dy = 0, usb_m.buttons_pressed = 0)
/* Zeiger an feste Stellen setzen: maus.txt (ms:x:y,...) */
static void zeiger_fest(void){ static char b[16000]; static const char *t; if (!t) { FILE *f = fopen("maus.txt", "rb"); if (f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); } t = b; }
    while (*t && (u32)atoi(t) <= of_time_us() / 1000) { int z, x, y; if (sscanf(t, "%d:%d:%d", &z, &x, &y) == 3) { maus_dx = x - (int)r32(D(0x485AD8)); maus_dy = y - (int)r32(D(0x485ADC)); } t = strchr(t, ','); t = t ? t + 1 : ""; } }
#endif
static void eingabe(void){
    static u8 an[0x180]; u8 soll[0x180]; static u32 vor; u32 t = plat_us(), d = t - vor; if (d < 8000) return; vor = t; if (d > 50000) d = 50000;
    of_input_state_t s; memset(&s, 0, sizeof s); of_input_poll(); of_input_state(0, &s); u32 b = s.buttons; int menue = bild_modus != 0x13;
    int x = s.joy_lx, y = s.joy_ly; if (x < -12000) b |= OF_BTN_LEFT; if (x > 12000) b |= OF_BTN_RIGHT; if (menue) { if (y < -12000) b |= OF_BTN_UP; if (y > 12000) b |= OF_BTN_DOWN; } if (s.trigger_r > 12000 || b & OF_BTN_R2) b |= OF_BTN_A; if (s.trigger_l > 12000 || b & OF_BTN_L2) b |= OF_BTN_B;      /* ein PlayStation-Controller am Analogizer meldet L2/R2 nur als Knoepfe */
   
    /* Was beim Wechsel ins Menue noch gehalten wird (Bremse, Gas, Richtung), hat dort eine andere Bedeutung und gilt erst nach dem Loslassen */
    static int m0; static u32 sperre; if (menue && !m0) sperre = b; m0 = menue; sperre &= b; b &= ~sperre; dos_uhr();
    /* Namensfeld: L/R wechseln den letzten Buchstaben. Steht der Zeiger auf dem gewaehlten Namen, haengt A einen an statt zu klicken; in der ganzen Liste loescht
     * B statt zurueckzugehen. Was beim Druecken galt, gilt bis zum Loslassen. L, R und B wiederholen sich gehalten */
    static u32 nk, ns, ab, vab; u32 ab_neu = b & ~vab & (OF_BTN_A | OF_BTN_B); vab = b; int zg = menue ? spiel_name_zeiger() : 0; if (zg == 2) ab |= ab_neu; else if (zg) ab |= ab_neu & OF_BTN_B; ab &= b;
    u32 k4 = (b & (OF_BTN_L1 | OF_BTN_R1)) | ab; b &= ~ab; int neu = k4 != nk; u32 dazu = k4 & ~nk; nk = k4; if (neu) ns = t + 400000;
    if (menue && spiel_name_offen()) { b &= ~OF_BTN_X; u32 w = neu ? dazu : (s32)(t - ns) >= 0 ? k4 & ~OF_BTN_A : 0; if (w) { if (!neu) ns = t + 100000; spiel_name(w & OF_BTN_B ? 0 : w & OF_BTN_A ? 2 : w & OF_BTN_R1 ? 1 : -1); } }
    static u32 vb = ~0u; static int vm, ja, offen; if (!(b & OF_BTN_A)) ja = 0; else if (spiel_frage && !(vb & OF_BTN_A)) ja = 1;      /* Bei einer Rueckfrage heisst A „Ja“ statt Klick, B (Esc) „Nein“ */
    if (b != vb || menue != vm || offen) { offen = 0; vb = b; vm = menue; memset(soll, 0, sizeof soll);
    if (menue) for (unsigned i = 0; i < sizeof km / sizeof *km; i++) { if (b & km[i].b) soll[km[i].t] = 1; } else for (unsigned i = 0; i < sizeof kr / sizeof *kr; i++) if (b & kr[i].b && !(ja && kr[i].b == OF_BTN_A)) soll[kr[i].t] = 1;
    if (ja) soll[spiel_ja()] = 1;
    for (int i = 1; i < 0x180; i++) if (soll[i] != an[i]) { if (hw_taste_von(1, i, soll[i], 0)) an[i] = soll[i]; else offen = 1; } }      /* Schlange voll: naechstes Mal */
    /* Tastatur und Maus am Dock. Knoepfe, Tastatur und Maus gelten nebeneinander. Welches Byte der Umschalttasten belegt ist, laesst die Beschreibung des Pocket offen */
    of_keyboard_state_t kb; of_input_keyboard_state(&kb); tastatur(kb.present, kb.keys, (kb.modifiers | kb.modifiers >> 8) & 255u);
    of_mouse_state_t ms; of_input_mouse_state(&ms); static int mx, my; if (!ms.present) memset(&ms, 0, sizeof ms); { static const u8 tempo[] = { 4, 2, 1, 8 }; int g = tempo[einstellung() >> 20 & 3]; mx += ms.dx * g; my += ms.dy * g; }
    /* Ein kurzer Klick gilt, bis das Spiel wieder nach der Maus gefragt hat, hoechstens 300 ms */
    static u32 klick, klick_us; if (klick && ((s32)(maus_zeit - klick_us) > 0 || t - klick_us > 300000)) klick = 0; if (ms.buttons_pressed & 3) klick = ms.buttons_pressed & 3, klick_us = t;
    int mdx = mx / 4, mdy = my / 4; mx %= 4; my %= 4;
    /* Zeiger: beschleunigt in einer Drittelsekunde von 120 auf 480 Punkte je Sekunde */
    static u32 seit; static int rx, ry; int zx = !!(b & OF_BTN_RIGHT) - !!(b & OF_BTN_LEFT), zy = !!(b & OF_BTN_DOWN) - !!(b & OF_BTN_UP); if (!zx && !zy) seit = t, rx = ry = 0; u32 g = (t - seit) / 900; int v = 120 + (int)(g > 360 ? 360 : g); if (!menue) v /= 2;        /* auch im Rennen: Die Pausenleiste kennt nur den Zeiger, das Rennen selbst beachtet ihn nicht */
    rx += zx * v * (int)(d / 100); ry += zy * v * (int)(d / 100); if (t - maus_zeit < 200000) maus_dx += rx / 10000, maus_dy += ry / 10000; else mdx = mdy = 0;      /* fragt gerade niemand nach dem Zeiger, sammelt sich auch nichts an */
    rx %= 10000; ry %= 10000; int k = (b & OF_BTN_A && !ja ? 1 : 0) | (menue && (b & OF_BTN_X) ? 2 : 0) | ((ms.buttons | klick) & 3); maus_dx += mdx; maus_dy += mdy;
#ifdef KNOEPFE
    zeiger_fest();
#endif
    if (k != maus_k) maus_dx += !!k - !!maus_k; maus_k = k; }      /* das Spiel beachtet Knoepfe erst, wenn sich die Maus geruehrt hat: beim Druecken einen Punkt hin, beim Loslassen zurueck */
#ifdef SKRIPT                               /* Pruefbau: Eingaben wie im Testprogramm am PC, aus tasten.txt und maus.txt */
static char *datei(const char *n){ static char b[2][4000]; static int k; char *z = b[k++]; FILE *f = fopen(n, "rb"); size_t l = f ? fread(z, 1, 3999, f) : 0; if (f) fclose(f); z[l] = 0; return z; }
static void skript(void){ static const char *t, *m; static int da; if (!da) da = 1, t = datei("tasten.txt"), m = datei("maus.txt"); u32 ms = plat_us() / 1000;
    while (t && *t && (u32)atoi(t) <= ms) { char *q = strchr(t, ':'); if (!q) { t = 0; break; } long s = strtol(q + 1, &q, 0); hw_taste((int)(s & 0x1FF), !(s & 0x1000), 0); t = *q == ',' ? q + 1 : 0; }
    while (m && *m && (u32)atoi(m) <= ms) { int z, x, y, k; if (sscanf(m, "%d:%d:%d:%d", &z, &x, &y, &k) == 4) { maus_dx = x - (int)r32(D(0x485AD8)); maus_dy = y - (int)r32(D(0x485ADC)); maus_k = k; } m = strchr(m, ','); if (m) m++; } }
#endif
#ifdef MESSEN
static u32 soll_us;               /* soll_us: Bildabstand, den das Spiel im Rennen verlangt (0x4A37D0, 51200 je Sekunde) */
#ifdef STAT
extern u32 stat_ip[4096], stat_n[4096];
static void karte_z(u32 c, u32 ip){ printf("K %x %x\n", (unsigned)c, (unsigned)ip);
#ifdef ZEIG
    static const u32 z[] = { ZEIG }; for (unsigned i = 0; i < sizeof z / 4; i++) if (z[i] == ip) { printf("D %x", (unsigned)c); for (int k = 0; k < 200; k++) printf(" %08x", (unsigned)((u32 *)(uintptr_t)c)[k]); printf("\n"); }
#endif
}
#endif
/* Die Spieluhr (0x485986) zaehlt in Schritten zu 5 ms (0x100): Ein Bild ist erst zu spaet, wenn es nach dem ersten Schritt ab dem Termin (0x4A3728) kommt */
static u32 spaet_n, spaet_b, spaet_max, rueck_max, rueck_sum; static void spaet(void){ static u32 uhr, termin, k0; u32 u = r32(D(0x4A3724)), n; if (u == uhr) { termin = r32(D(0x4A3728)); return; }
    n = r32(D(0x485986)) - u; if (n < 0x4000) { n = (n >> 8) * 5; rueck_sum += n; if (n > rueck_max) rueck_max = n; }      /* Haken 9 hat den Beginn um den Rueckstand zurueckdatiert */
    n = (termin + 255) & ~255u; if (termin > uhr && termin - uhr < 0x4000 && u > n && u - n < 0x40000) { n = (u - n) >> 8; spaet_n += n; spaet_b++; if (n > spaet_max) spaet_max = n; if (n > 3) printf("HAKT %u ms: %u ms, %u neue Bloecke\n", (unsigned)(plat_us() / 1000), (unsigned)n * 5, (unsigned)(jit_bloecke - k0)); }
    uhr = u; termin = r32(D(0x4A3728)); k0 = jit_bloecke; }
#ifdef SPRUNGSTAT
extern u32 ss_ip[8192], ss_n[8192][2];
#endif
/* Jede Luecke zwischen zwei Bildern ueber 90 ms, aufgeteilt */
static void luecke(u32 t){ extern u32 jit_us; static u32 t0, j0, l0, b0, f0, w0; if (t - t0 > 90000 && bild_modus == 0x13) printf("LUECKE bei %u ms: %u ms, uebersetzt %u ms (%u Bloecke, %u Leerungen), gelesen %u ms, gewartet %u ms, verlangt %u ms, Stapel %u\n", (unsigned)(t / 1000), (unsigned)(t - t0) / 1000, (unsigned)(jit_us - j0) / 1000, (unsigned)(jit_bloecke - b0), (unsigned)(jit_leerungen - f0), (unsigned)(lese_z.us - l0) / 1000, (unsigned)(warte_us - w0) / 1000, (unsigned)r32(D(0x4A37D0)) * 5 / 256, (unsigned)lese_z.stapel); t0 = t; j0 = jit_us; l0 = lese_z.us; b0 = jit_bloecke; f0 = jit_leerungen; w0 = warte_us; }
static void messen(u32 t){ static u32 ts, sc0, b0, w0, l0, k0, s0, z0; if (t - ts < 1000000) return; ts = t;
    printf("MARKE%u\n", (unsigned)(t / 1000000)); printf("STAT %u s: %u Bilder, Leerlauf %u ms, verlangt %u ms, zu spaet %u ms in %u (max %u), Rueckstand max %u Summe %u, neue Bloecke %u, voraus %u, Leerungen %u, einzeln %u, Code %u KB, Vorrat %d, Treffer %u, falsch %u, Weichen %u, Einstiege %u, Rueckspruenge %u, Ziele %u, gelesen %u nebenher %u selbst, Schlaf %u ms, Ton %d, ip %x\n", (unsigned)(t / 1000000), (unsigned)(bild_zahl - b0), (unsigned)(warte_us - w0) / 1000, (unsigned)(soll_us - z0) / 1000, (unsigned)spaet_n * 5, (unsigned)spaet_b, (unsigned)spaet_max * 5, (unsigned)rueck_max, (unsigned)rueck_sum, (unsigned)(jit_bloecke - k0), (unsigned)jit_vor_n, (unsigned)(jit_leerungen - l0), (unsigned)(jit_schritte - s0), (unsigned)(jit_worte / 256), vorab_stand(), (unsigned)vorab_z.treffer, (unsigned)vorab_z.falsch, (unsigned)vorab_z.weichen, (unsigned)vorab_z.einstiege, (unsigned)vorab_z.rueck, (unsigned)vorab_z.ziele, (unsigned)lese_z.nebenher, (unsigned)lese_z.selbst, (unsigned)(schlaf_us - sc0) / 1000, ring - of_audio_free(), (unsigned)cpu.ip); b0 = bild_zahl; sc0 = schlaf_us; w0 = warte_us; z0 = soll_us; spaet_n = spaet_b = spaet_max = rueck_max = rueck_sum = 0; l0 = jit_leerungen; k0 = jit_bloecke; s0 = jit_schritte;
#ifdef SPRUNGSTAT
    if (t / 1000000 == 49) memset(ss_n, 0, sizeof ss_n); if (t / 1000000 == 125) for (int i = 0; i < 8192; i++) if (ss_n[i][0] > 2000) printf("SPR %x %u %u\n", (unsigned)ss_ip[i], (unsigned)ss_n[i][0], (unsigned)ss_n[i][1]);
#endif
#ifdef STAT
    if (t / 1000000 == STAT) { printf("Gast %x\n", (unsigned)gm); jit_karte(karte_z); for (int i = 0; i < 4096; i++) if (stat_ip[i] && stat_n[i] > 300) printf("E %x %u\n", (unsigned)stat_ip[i], (unsigned)stat_n[i]); }
#endif
    fflush(stdout); }
#endif

int main(void){
    of_audio_init(); ring = of_audio_free(); gm = gast; vram = bildspeicher; bild_warten = gpu_gelesen; ganz_holen = gpu_bild_holen; oeffnen();
    int e = platte_start(); if (e) { static const char *const W[] = { "", "The .gog file is missing or not the MegaRace 2 CD image.", "The .zip file is missing or not readable.", "The .zip file has no matching M.EXE (GOG version 1.01)." }; static char t[900];
        snprintf(t, sizeof t, "  MegaRace 2 core " VERSION " - game files needed\n\n  %s\n\n  This core contains no game data. From your own copy of\n  the game (GOG.com) put two files on the SD card, in\n  /Assets/megarace2/common/ :\n\n    megarace2-XX.gog  the CD image MEGARACE2.gog\n    megarace2-XX.zip  the other files, zipped:\n                      M.EXE, *.INI, *.DIG, *.HLZ,\n                      *.DAT, CARS, DATA640, MUSIC, OBJS,\n                      RESO, SFX, SOURIS, TEXTE\n\n  XX is de, en or fr, the entry chosen at the start.", W[e]); halt(t); }
    sichern_laden(); platte_vorgabe(); of_file_set_idle_hook(beim_lesen);
    of_video_mode_t m = { .width = 640, .height = 480, .stride = 640, .color_mode = OF_VIDEO_MODE_8BIT }; of_video_init(); of_video_set_mode(&m); of_video_set_display_mode(OF_DISPLAY_FRAMEBUFFER);
    for (;;) {
        u32 n; ton_aus(); memset(gast, 0, GAST); u8 *b = platte_holen("M.EXE", &n); if (!b) halt("  M.EXE could not be read from the SD card.\n\n  Please quit the core and start it again."); if (le_laden(b, n) || spiel_vorbereiten(b, n)) halt("  M.EXE is a different version.\n\n  Needed: GOG version 1.01 in English, French or German."); free(b); dos_start(dos_code == 100 ? "GAME" : ""); hw_init(); jit_start();
        u32 tb = 0; int gezeigt = -1;
        while (!dos_ende) {
#ifdef DEMO_LAUF                            /* Pruefbau: immer dieser Lauf, 0 und 1 mit Waffen, 2 ohne und mit vier Wagen */
            w32(D(0x4D1BC4), DEMO_LAUF);
#ifdef DEMO_ECHT
            if (bild_modus == 0x13) w32(D(0x49D080), 40000);      /* der eigene Wagen bleibt heil */
#endif
#endif
#ifdef KURZRENNEN                           /* Pruefbau (mit -DDEMO -DDEMO_ECHT): jedes Rennen geht nur ueber so viele Runden und wird gewonnen, damit die drei Laeufe einer Strecke schnell aufeinander folgen */
            if (bild_modus == 0x13) { if (KURZRENNEN) w32(D(0x4A3914), KURZRENNEN); w32(D(0x49D080), 40000); w32(D(0x4D2188), 0);
#ifdef RENNZEIT                             /* ... und endet nach so vielen Millisekunden auf dem gewoehnlichen Weg */
                static u32 rs, rl = 99, rn; rn = r32(D(0x4D1BC4)) | r32(D(0x4D1BC8)) << 8; if (rn != rl) rl = rn, rs = 0; if (r32(D(0x4A3914)) && cpu.ip - 0x412149 < 8) { if (!rs) rs = plat_us() | 1; else if (plat_us() - rs > RENNZEIT * 1000u) w32(D(0x4A3918), ~0u); }
#endif
                }
            { static u32 l = 99; u32 n = r32(D(0x4D1BC4)) | r32(D(0x4D1BC8)) << 8; if (n != l) { l = n; plat_log("[%u ms] LAUF %u, STRECKE %u\n", (unsigned)(plat_us() / 1000), (unsigned)(n & 255), (unsigned)(n >> 8)); dos_lage(); }
              static u32 md; if (bild_modus != md) { md = bild_modus; plat_log("[%u ms] MODUS %x\n", (unsigned)(plat_us() / 1000), (unsigned)md); dos_lage(); } }
#endif
#ifdef FEST
            if (fest()) continue;
#endif
            spiel_cheats(einstellung()); static int war; int kurz = 0; if (vorab_eilig) vorab_fertig(); else if (cpu.ip - 0x412149 < 8 && r32(D(0x485986)) < r32(D(0x4A3728))) 
#ifdef FEST
                kurz = 0;
#else
                kurz = vorab_schritt(0);
#endif
                 /* das Spiel wartet auf den Bildtakt: Zeit fuer den Vorrat */
            vorab_pumpen(); static int ruhig;
            int wn = wartet_nur(cpu.ip); if (ruhig && wn && !kurz && !war && hw_frei_us() >= 1200) schlafen(); else ruhig = 0;      /* ruhig: Der letzte Durchgang hat nur gewartet */
            if (menue_liest) gpu_gelesen(0), menue_liest = 0; else if (ganz_stand == 1) ganz_fest();      /* bevor das Spiel sein Menuebild wieder beschreibt */
            u32 frei; int stueck = kurz || war || ruhig || hw_taste_wartet() ? 16 : (frei = hw_frei_us()) > 3500 ? 3000 : frei > 1800 ? 2000 : 1000; war = kurz;      /* war: Unterbrechung aus der Wartezeit heraus, danach gleich wieder an den Vorrat */
#ifdef MESSEN
            u32 t0 = plat_us(); int w = cpu.ip - 0x412149 < 8; if (w && !fertig_us) fertig_us = t0; static u32 bz; jit_lauf(stueck); u32 t = plat_us(); spaet(); if (bz != bild_zahl) { luecke(t); bz = bild_zahl; soll_us += r32(D(0x4A37D0)) * 625 / 32; } if (w && cpu.ip - 0x412149 < 8) warte_us += t - t0; messen(t);
#else
            jit_lauf(stueck); u32 t = plat_us();
#endif
            ruhig = wn && wartet_nur(cpu.ip);
            hw_poll();
#ifdef SKRIPT
            skript(); (void)eingabe;
#else
            eingabe();
#endif
            /* zweiseitige Modi: beim Umschalten der Seite, kommt dazu noch eine Palette, erst mit ihr; ganze Menuebilder sofort; sonst hoechstens 30-mal je Sekunde */
            if (bild_modus == 3) continue; static u32 ts; static int sv; if (bild_seite && !sv) ts = t; sv = bild_seite; if (bild_seite && (pal_folgt || (dac_neu && !cpu.iff)) && t - ts < 200000) continue;      /* ab dem Umschalten gerechnet: Auch nach einem langen Bild kommt das naechste erst mit seinen Farben */
            /* das erste Bild nach einer Pause: Blendet das Spiel gleich darauf auf, setzt es kurz die vollen und dann schwarze Farben. Darum erst zeigen, wenn die Farben 4 ms lang stehen */
            { static u32 pn, tp; if (pal_nr != pn) pn = pal_nr, tp = t; if (bild_modus == 0x13 && bild_seite && dac_neu && t - tb > 200000 && t - tp < 4000) continue; }
             if (bild_modus == 0x13 ? bild_seite || (bild_neu && t - tb > 100000) : bild_neu && (bild_seite || t - tb > 33000)) { bild_seite = bild_neu = 0; tb = t; zeigen(); gezeigt = 1; } else if (dac_neu && gezeigt > 0 && t - tb > 16000) palette(); }
        } }
