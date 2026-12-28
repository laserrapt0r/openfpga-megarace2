/* SPDX-License-Identifier: GPL-3.0-or-later */
/* dos.h - was ein DOS/4GW-Programm um sich herum erwartet: DOS, DPMI, BIOS, VESA, Maus, VDI-Tontreiber; Hardware in hw.c */
#ifndef DOS_H
#define DOS_H
#include "x86.h"
#define PUFFER 0xDC03D0u                            /* hierhin zieht der zweite Bildpuffer des Spiels um (128000 Byte) */
#define PUFFER3 0xDA03D0u                           /* dritter Bildpuffer: Waehrend die Grafikeinheit einen liest, beschreibt das Spiel einen freien */
#define HEAP_ENDE 0xDA0000u                         /* Das Spiel fordert nur beim Start Speicher an und kommt bis 0xBC3000 */
#define GAST 0xE00000u                              /* 14 MB Gastspeicher; was frueher bis 24 MB brach lag, gehoert dem Vorrat */
/* dahinter, fuer das Spiel unsichtbar: Vorrat an entpackten Bildern des Streckenfilms (vorab.c) */
#ifndef VOR_N
#define VOR_N 228
#endif
#ifndef VOR_ABSTAND
#define VOR_ABSTAND 0x1F800u                        /* 400 Zeilen zu 320 Byte und 3 Zeilen Luft: Der Film fuellt nur 350 Zeilen, aber bei Pause und Szenenwechsel kopiert das Spiel ganze Bilder */
#endif
#ifndef VOR_NEBEN
#define VOR_NEBEN 32                                /* so viele Bilder fuer den anderen Weg an der naechsten Weiche */
#endif
#define VOR_BL 0xA400u                              /* groesster Block im Film: 39.660 Byte */
#define VOR_PUFFER (GAST + 0x3D0u)
#define VOR_BLOCK (GAST + VOR_N * VOR_ABSTAND + 0x1000u)
#define VOR_BLOECKE (VOR_N * 0x3800u)               /* im Mittel 13 KB je Block */
#define VOR_STAPEL (VOR_BLOCK + VOR_BLOECKE + 0xF00u)
#define VOR_ENDE (VOR_STAPEL + 0x40u)               /* Ruecksprungadresse: Entpacker fertig */
#define GAST_ALLES (VOR_STAPEL + 0x100u)
#define HEAP0 0x900000u                             /* ab hier vergibt DPMI Speicher */
#define FLACH_CS 0x170u
#define FLACH_DS 0x178u
/* dos.c */
int  le_laden(const u8 *b, u32 n);                  /* 0 = gut */
extern u8 code_zeiger[];
void dos_start(const char *args);
void dos_lage(void);                                                   /* Pruefbau -DKURZRENNEN */
u32  dos_basis(u32 sel);
int  dos_vektor(int n, u16 *sel, u32 *off);         /* 1 = Programm hat diese Unterbrechung uebernommen */
void dos_int(int n);
void vesa_banken(void); void vesa_ganz(u32 q); void bild_planar(int hoch); void hw_modus(void);
extern int dos_ende, dos_code;
extern int bild_modus, bild_b, bild_h;              /* 0x13 oder VESA-Nummer */
extern u32 bild_start;                              /* Versatz des sichtbaren Bildes im Bildspeicher */
extern u8 *vram; extern int vesa_bank;
extern u32 ganz_q; extern int ganz_stand; extern void (*ganz_holen)(u8 *ziel); void ganz_fest(void);      /* Menuebild ohne Kopie, s. vesa_ganz */
#define VRAM_GROSS 0x100000u
/* hw.c */
void hw_init(void);
int hw_taste_wartet(void);                         /* Taste noch nicht zugestellt */
int hw_faellig(void);                              /* Zeitgeber und Ton nachfuehren, aber nichts zustellen: 1 = hw_poll haette etwas */
u32  hw_frei_us(void);
void hw_poll(void);                                 /* Zeitgeber nachfuehren, faellige Unterbrechung zustellen */
void hw_warten(void);
u32  io_in(u32 p, int z);
void io_out(u32 p, u32 v, int z);
int  hw_taste(int scan, int an, int zeichen);       /* 0x100 = E0-Vorsatz; zeichen fuer das BIOS: 0 = nach dessen Tabelle, 1 = keins. 0 = Schlange voll */
int  hw_taste_von(int wer, int scan, int an, int zeichen);      /* dasselbe fuer mehrere Quellen: 1 Knoepfe, 2 USB-Tastatur */
int  hw_taste_leer(void);
void tastatur(int da, const u32 *keys, u32 mod);    /* USB-Tastatur, s. tastatur.c */
int  bios_taste(int weg);
void bios_ablegen(u32 v);                         /* Scancode << 8 | Zeichen in den Tastenpuffer */
int  taste_zu(int zeichen);
/* Schalter aus dem Core-Menue (Bits 4 bis 18 der Einstellung, Namen in tools/paket.py) */
enum { CH_TEMPO = 1 << 4, CH_KARTE = 1 << 5, CH_ABBRUCH = 1 << 6, CH_RUNDEN = 15 << 8, CH_GELD = 1 << 12, CH_GELD_IMMER = 1 << 13, CH_HEIL = 1 << 14, CH_MUNITION = 1 << 15, CH_STRECKE = 7 << 16, CH_ALLE = 0x7FF70 };
void spiel_cheats(u32 einst);
int  spiel_ruecklauf_egal(void);   /* das Spiel wartet nur wegen der Palette auf den Ruecklauf; das erledigt hier die Bildausgabe */
extern int spiel_frage;      /* Das Spiel zeigt eine Rueckfrage und wartet auf die Taste */
void spiel_wartet(void);
int  spiel_sprache(void);         /* 'd', 'e' oder 'f' */
int  spiel_ja(void);              /* Taste, mit der das Spiel seine Rueckfragen bejaht (je nach Sprache) */
void spiel_fragt(void);           /* INT 21 AH=0B: Kommt die Abfrage aus einem Namensfeld? */
int  spiel_name_offen(void);      /* ein Menue mit Namensfeld (Spielstaende, Wiedergaben) nimmt gerade Zeichen an */
int  spiel_name_zeiger(void);     /* 2 auf dem gewaehlten Namen, 1 sonst in der Liste, 0 woanders */
void spiel_name(int was);         /* -1/1 letzten Buchstaben wechseln, 2 anhaengen, 0 loeschen, 3 nur den Vorgabenamen leerer Plaetze loeschen */
void bios_int9(void);
extern u8 dac[768]; extern int dac_neu, pal_folgt; extern u32 pal_nr;      /* pal_nr zaehlt die gesetzten Paletten; pal_folgt: zur eben umgeschalteten Seite kommt gleich noch eine Palette */
extern int maus_x, maus_y, maus_k, maus_dx, maus_dy; extern u32 maus_zeit;      /* maus_zeit: letzte Abfrage der Bewegung */
u32 dos_uhr(void);
extern int bild_neu, bild_seite;                 /* etwas gezeichnet; andere Seite sichtbar */
/* spiel.c */
extern u32 dv;                                      /* Abstand der Daten von der deutschen Fassung */
#define D(a) ((a) + dv)
int  spiel_vorbereiten(const u8 *datei, u32 dateilaenge);            /* 0 = passende Fassung */
void haken(int nr);
struct bild_direkt { u32 z, s, n, s2, n2; int offen, gezeigt; }; extern struct bild_direkt bild; extern void (*bild_warten)(int vorletztes); void bild_fest(void); int bild_veraltet(void); void bild_vergessen(void);
int  spiel_palette_folgt(void); extern u32 beginn_us, beginn_d;
/* vorab.c */
extern u32 bild_zahl; extern int vorab_eilig; extern struct vorab_zahlen { u32 bilder, treffer, falsch, weichen, einstiege, rueck, ziele; } vorab_z;
int vorab_schritt(int eilig); void vorab_pumpen(void); void vorab_fertig(void); void vorab_vergessen(void); int vorab_holen(u32 *z); void vorab_ab(void); int vorab_puffer(int warten, u32 *a); void vorab_frei(u32 a); int vorab_puffer_da(u32 a); int vorab_stand(void); int vorab_laeuft(void); extern u32 vorab_gehalten; void vorab_ab_bei(u32 a);
/* ton.c */
int  vdi(int n, u32 *r, u32 es, u32 ds);
void ton_takt(void); void ton_aus(void);
/* Plattform */
void plat_ton(const u8 *p, u32 n, u32 rate, int fmt);   /* n Werte je Kanal; fmt: 1 = Stereo, 2 = 16 Bit mit Vorzeichen, sonst 8 Bit ohne */
u32  plat_us(void);
void plat_pause(u32 us);
void plat_log(const char *f, ...);
void plat_ende(int c);
int  plat_auf(const char *name, int art);           /* 0 lesen, 1 schreiben/lesen, 2 neu anlegen; -1 = fehlt */
void plat_zu(int h);
s32  plat_lesen(int h, void *p, u32 n);
s32  plat_schreiben(int h, const void *p, u32 n);
s32  plat_platz(int h, s32 o, int von);
int  plat_weg(const char *name);
#endif
