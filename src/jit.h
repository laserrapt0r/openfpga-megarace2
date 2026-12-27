/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef JIT_H
#define JIT_H
#include "x86.h"
void jit_start(void);                       /* einmal nach dem Laden des Programms */
void jit_lauf(s32 schleifen);               /* laeuft, bis so viele Ruecksprunge in Schleifen gemacht sind oder der Hauptlauf gebraucht wird */
extern u32 jit_leerungen, jit_bloecke, jit_worte, jit_schritte, jit_raus;
int jit_voraus(u32 us);                     /* noch nie gelaufenen, aber fest erreichbaren Code uebersetzen, etwa us Mikrosekunden lang; 0 = nichts mehr zu tun */
void jit_spuelen(void);                     /* danach, ehe wieder Uebersetztes laeuft */
extern u32 jit_vor_n;
u32 jit_leben(u32 ip);
u32 jit_x86(u32 pc);                        /* fuer Profile: Codeadresse -> x86-Adresse */
void jit_karte(void (*f)(u32 c, u32 ip));
#endif
