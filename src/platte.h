/* SPDX-License-Identifier: GPL-3.0-or-later */
/* platte.h - Laufwerke des Spiels: C: aus einem ZIP (gelesen) und dem Speicher (geschrieben), D: aus dem CD-Abbild (ISO 9660) */
#ifndef PLATTE_H
#define PLATTE_H
#include "x86.h"
enum { ABBILD, ARCHIV };
/* von der Oberflaeche */
int   roh_lesen(int was, u32 ab, void *p, u32 n);   /* 1 = alles gelesen */
u32   roh_groesse(int was);
int   roh_bereit(u32 ab, u32 n);                    /* Stueck des Abbilds lesbar, ohne zu warten? Sonst wird es nebenher geholt */
void  roh_voraus(u32 ab, u32 ende);                /* ab hier wird gleich weitergelesen */
void  geschrieben(void);                            /* eine Datei auf C: wurde geschlossen: Gelegenheit zum Sichern */
int   platte_aendern(const char *name, u32 ab, const void *alt, const void *neu, u32 n);      /* Stelle einer geschriebenen Datei ersetzen, wenn dort noch alt steht */
void  sichern_faellig(void);                       /* demnaechst sichern */
void  sichern_nachholen(void);                      /* das Spiel braucht gleich seine Spielstaende: letzte Gelegenheit, sie zu laden */
/* fuer die Oberflaeche */
int   platte_start(void);                           /* 0 = gut, 1 = Abbild, 2 = Archiv, 3 = M.EXE fehlt oder andere Fassung */
u8   *platte_holen(const char *name, u32 *laenge);  /* ganze Datei von C:, mit free() freigeben */
u32   platte_sichern(u8 *z, u32 platz);             /* alle geschriebenen Dateien am Stueck; Laenge */
void  platte_laden(const u8 *q, u32 n);
void platte_vorgabe(void);
extern u32 cd_stelle, cd_anfang, cd_ende;           /* im Abbild: hinter dem zuletzt gelesenen Stueck, Anfang und Ende seiner Datei */
int   platte_raeumen(void);                         /* geliehene Bildpuffer zurueckgeben; 0 = geht gerade nicht */
u8   *vorab_leihen(u32 n);                          /* vorab.c: brachliegende Bildpuffer am Stueck, 0 = keine frei */
void  vorab_rueckgabe(u8 *p, u32 n);
int   vorab_liefern(u32 ab, void *z, u32 n);        /* vorab.c */
#endif
