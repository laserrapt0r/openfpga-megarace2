/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef LESEN_H
#define LESEN_H
int  lesen_oeffnen(int was, const char *n);
void lesen_ruhe(void);                      /* vor jedem anderen Dateizugriff: wartet, bis nichts mehr nebenher laeuft */
int  lesen_frei(void);                      /* nichts laeuft nebenher, und das ist auch sicher */
void lesen_nutzen(void);                    /* das OS wartet gerade auf die Karte */
extern struct lese_zahlen { u32 nebenher, selbst, us, stapel, verloren; } lese_z;
void lesen_retten(int an);
#endif
