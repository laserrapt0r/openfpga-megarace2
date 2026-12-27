/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "x86.h"
/* je Opcode: 1 = ModRM, 2 = imm8, 4 = imm16/32, 8 = imm16, 16 = rel8, 32 = rel32, 64 = moffs */
static const u8 T1[256] = {
 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0, 1,1,1,1,2,4,0,0,
 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,1,1,0,0,0,0, 4,5,2,3,0,0,0,0, 16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,
 3,5,3,3,1,1,1,1,1,1,1,1,1,1,1,1, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 64,64,64,64,0,0,0,0,2,4,0,0,0,0,0,0, 2,2,2,2,2,2,2,2,4,4,4,4,4,4,4,4,
 3,3,8,0,1,1,3,5,8|2,0,8,0,0,2,0,0, 1,1,1,1,2,2,0,0,1,1,1,1,1,1,1,1, 16,16,16,16,2,2,2,2,32,32,0,16,0,0,0,0, 0,0,0,0,0,0,1,1,0,0,0,0,0,0,1,1 };
static u32 T2(u32 o){ if ((o & 0xF0) == 0x80) return 32; if ((o & 0xF8) == 0xC8 || o == 0xA2 || o == 0x31 || o == 0xA0 || o == 0xA1 || o == 0xA8 || o == 0xA9 || o == 0x77) return 0; if (o == 0x0B) return 2; if (o == 0xA4 || o == 0xAC || o == 0xBA || (o >= 0x70 && o <= 0x73)) return 3; return 1; }
void dec(In *d, u32 ip){
    const u8 *s = gm + ip, *p = s; { u32 *z = (u32 *)d; for (unsigned i = 0; i < sizeof *d / 4; i++) { z[i] = 0; __asm__ volatile(""); } } d->ip = ip; d->osz = 4; d->base = d->idx = -1;
    for (;; p++) { if (*p == 0x66) d->osz = 2; else if (*p == 0x67) d->a16 = 1; else if (*p == 0xF2 || *p == 0xF3) d->rep = *p; else if (*p == 0x26) d->seg = 1; else if (*p == 0x64) d->seg = 5; else if (*p == 0x65) d->seg = 6; else if (*p == 0x3E) d->seg = 4; else if (*p == 0x2E || *p == 0x36) d->seg = 2; else if (*p == 0xF0) ; else break; }
    u32 f; d->op = *p++; if (d->op == 0x0F) { d->esc = 1; d->op = *p++; f = T2(d->op); } else f = T1[d->op];
    if (f & 1) { u8 m = *p++; d->mod = m >> 6; d->reg = m >> 3 & 7; d->rm = m & 7;
        if (d->mod != 3) { d->mem = 1; int b = d->rm; if (b == 4) { u8 q = *p++; b = q & 7; if ((q >> 3 & 7) != 4) { d->idx = q >> 3 & 7; d->sc = q >> 6; } }
            if (b == 5 && d->mod == 0) { memcpy(&d->disp, p, 4); p += 4; } else { d->base = (s8)b; if (d->mod == 1) d->disp = (s8)*p++; else if (d->mod == 2) { memcpy(&d->disp, p, 4); p += 4; } } } }
    if (!d->esc && (d->op == 0xF6 || d->op == 0xF7) && d->reg < 2) f |= d->op == 0xF6 ? 2 : 4;
    if (f & 64) { memcpy(&d->disp, p, 4); p += 4; d->mem = 1; }
    if (f & 8) { u16 v; memcpy(&v, p, 2); p += 2; d->imm2 = v; if (!(f & 2)) d->imm = v; }
    if (f & 2) d->imm = (u32)(s32)(s8)*p++;
    if (f & 4) { if (d->osz == 2) { u16 v; memcpy(&v, p, 2); p += 2; d->imm = v; } else { memcpy(&d->imm, p, 4); p += 4; } }
    if (!d->esc && (d->op == 0x9A || d->op == 0xEA)) { memcpy(&d->imm, p, 4); u16 v; memcpy(&v, p + 4, 2); d->imm2 = v; p += 6; }
    if (f & 16) { s8 v = (s8)*p++; d->imm = (u32)(p - gm) + (u32)(s32)v; }
    if (f & 32) { u32 v; memcpy(&v, p, 4); p += 4; d->imm = (u32)(p - gm) + v; }     /* Sprungziele sind fertige Adressen */
    d->len = (u8)(p - s);
}
