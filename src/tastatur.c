/* SPDX-License-Identifier: GPL-3.0-or-later */
/* tastatur.c - USB-Tastatur (HID-Nummern) als PC-Tastatur: Scancodes fuer das Spiel, dazu das Zeichen nach der Belegung zur Sprache des Spiels */
#include "dos.h"
#define E0 0x100
/* HID 0x04 bis 0x64 -> Scancode, 0 = gibt es hier nicht */
static const u16 hid[] = { 0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C,      /* A-Z */
    2,3,4,5,6,7,8,9,10,11, 0x1C,1,0x0E,0x0F,0x39, 0x0C,0x0D,0x1A,0x1B,0x2B,0x2B,0x27,0x28,0x29,0x33,0x34,0x35, 0x3A,                                               /* 1-0, Enter bis Feststelltaste */
    0x3B,0x3C,0x3D,0x3E,0x3F,0x40,0x41,0x42,0x43,0x44,0x57,0x58, 0,0x46,0, E0|0x52,E0|0x47,E0|0x49,E0|0x53,E0|0x4F,E0|0x51, E0|0x4D,E0|0x4B,E0|0x50,E0|0x48,       /* F1-F12, Einfg bis Pfeile */
    0x45,E0|0x35,0x37,0x4A,0x4E,E0|0x1C, 0x4F,0x50,0x51,0x4B,0x4C,0x4D,0x47,0x48,0x49,0x52,0x53, 0x56 };                                                            /* Ziffernblock, <> */
static const u16 umsch[8] = { 0x1D, 0x2A, 0x38, 0, E0|0x1D, 0x36, E0|0x38, 0 };      /* Strg, Umschalt, Alt, Win links und rechts */
/* Scancodes 0x02 bis 0x35 ohne und mit Umschalttaste; ~ steht fuer: kein Zeichen, das das Spiel annimmt (es kennt Leerzeichen bis z) */
static const char us[2][53] = { "1234567890-=~~qwertyuiop[]~~asdfghjkl;'`~\\zxcvbnm,./",
        "!@#$%^&*()_+~~QWERTYUIOP~~~~ASDFGHJKL:\"~~~ZXCVBNM<>?" },
    de[2][53] = { "1234567890~~~~qwertzuiop~+~~asdfghjkl~~^~#yxcvbnm,.-",
        "!\"~$%&/()=?`~~QWERTZUIOP~*~~ASDFGHJKL~~~~'YXCVBNM;:_" },
    fr[2][53] = { "&~\"'(-~_~~)=~~azertyuiop^$~~qsdfghjklm~~~*wxcvbn,;:!",
        "1234567890~+~~AZERTYUIOP~~~~QSDFGHJKLM%~~~WXCVBN?./~" };
/* Zeichen einer Taste nach der Belegung zur Sprache: 0 = keine Zeichentaste (gilt die Tabelle des BIOS), 1 = nichts eingeben */
static int zeichen(int s, int hoch, int fest, int sprache){
    if (s == 0x3A || s == 0x45 || s == 0x46) return 1; if (s >= 0x47 && s <= 0x53 && s != 0x4A && s != 0x4E) return "789\001456\0011230."[s - 0x47]; if (s == 0x37) return '*'; if (s == 0x4A) return '-'; if (s == 0x4E) return '+';
    if (s == 0x56) return sprache == 'e' ? hoch ? 1 : '\\' : hoch ? '>' : '<';
    if (s < 2 || s > 0x35 || s == 0x0E || s == 0x0F || s == 0x1C || s == 0x1D || s == 0x2A) return 0;
    const char (*b)[53] = sprache == 'd' ? de : sprache == 'f' ? fr : us; int z = b[0][s - 2]; if (hoch != (fest && z >= 'a' && z <= 'z')) z = b[1][s - 2]; return z == '~' ? 1 : z; }
/* keys: 256 Bits, gedrueckte Tasten nach HID; mod: Umschalttasten in der HID-Reihenfolge. Aufruf alle paar Millisekunden. Gehaltene Zeichentasten und Pfeile
 * hoch/runter wiederholen sich nur in einem Namensfeld */
void tastatur(int da, const u32 *keys, u32 mod){
    static u32 vor[8], vm, wann; static int fest, wh, wz; static u8 zb[13]; u32 leer[8] = { 0 }; if (!da) keys = leer, mod = 0; else if (keys[0] & 14) return;      /* 1 bis 3: Die Tastatur kann die vielen Tasten nicht mehr unterscheiden */
    int sp = spiel_sprache(), hoch = (mod & 0x22) != 0; u32 t = plat_us();
    for (int i = 0; i < 8; i++) if ((mod ^ vm) >> i & 1 && (!umsch[i] || hw_taste_von(2, umsch[i], mod >> i & 1, 1))) vm ^= 1u << i;
    for (int w = 0; w < 8; w++) for (u32 d = keys[w] ^ vor[w]; d; d &= d - 1) { u32 bit = d & -d; int u = w * 32 + __builtin_ctz(d), an = (keys[w] & bit) != 0, s = u >= 4 && u - 4 < (int)(sizeof hid / sizeof *hid) ? hid[u - 4] : 0; int z = s & E0 ? 0 : zeichen(s, hoch, fest, sp);
        /* Ziffernblock im Namensfeld: als obere Ziffernreihe, denn 8 und 2 sind fuer das Spiel sonst Pfeile. Loslassen immer wie gedrueckt */
        int bl = s >= 0x47 && s <= 0x53 ? s - 0x47 : -1; if (bl >= 0) { int e = an ? z >= '0' && z <= '9' && spiel_name_offen() ? z == '0' ? 11 : z - '0' + 1 : 0 : zb[bl]; if (e) s = e; if (an) zb[bl] = (u8)e; }
        if (an && (z > 1 || s == 0x39 || s == 0x0E) && spiel_name_offen()) spiel_name(3);      /* der erste Druck ersetzt den Vorgabenamen */
        if (s && !hw_taste_von(2, s, an, z)) continue;      /* Schlange voll: naechstes Mal */
        vor[w] ^= bit; if (s == 0x3A && an) fest = !fest; if (an) wh = (s && s < 0x3A && s != 0x1C && s != 1 && s != 0x0F) || s == 0x148 || s == 0x150 ? s : 0, wz = z, wann = t + 500000; else if (s == wh) wh = 0; }
    if (wh && (s32)(t - wann) >= 0) { wann = t + 60000; if (spiel_name_offen() && hw_taste_leer()) hw_taste(wh, 1, wz); } }
