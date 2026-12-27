/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SICHERN_H
#define SICHERN_H
void sichern_name(const char *n);           /* Sicherungsdatei der gewaehlten Sprachfassung */
void sichern_laden(void);                   /* beim Start; klappt es nicht, holt es sichern_nachholen (platte.h) nach */
void sichern_takt(void);                    /* misslungenes Sichern wiederholen */
#endif
