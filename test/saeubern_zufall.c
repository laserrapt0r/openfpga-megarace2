/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Zufallstest fuer saeubern() aus src/jit.c, laeuft am PC: zufaellige RISC-V-Folgen mit Seitenausstiegen und Sprungzielen laufen vor und nach dem Streichen in
 * einem kleinen Interpreter; an jedem Ausstieg muessen Register und Speicher gleich sein.
 *   sed -n '/^static s32 sprungweite/,/^#define N_KURZ/p;/^#define LUECKE/,/^\/\* Stueck fuer Stueck/p' src/jit.c > /tmp/saeubern.inc
 *   gcc -O2 -I/tmp -o /tmp/saeubern test/saeubern_zufall.c && /tmp/saeubern 2000000 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int16_t s16; typedef int32_t s32;
static u32 *marke[1024]; static int n_marke;
#include "saeubern.inc"
static u32 z = 2463534242u; static u32 zu(void){ z ^= z << 13; z ^= z >> 17; z ^= z << 5; return z; }
#define SP_N 4096u
typedef struct { u32 r[32]; u8 m[SP_N]; int ende; } Zst;
static u32 lies(const Zst *s, u32 a, int n){ u32 v = 0; for (int i = 0; i < n; i++) v |= (u32)s->m[(a + (u32)i) % SP_N] << 8 * i; return v; }
static void lauf(const u32 *c, int n, Zst *s){
    for (int i = 0; i < n; ) { u32 w = c[i], op = w & 127, d = w >> 7 & 31, f = w >> 12 & 7, a = s->r[w >> 15 & 31], b = s->r[w >> 20 & 31], v = 0; s32 im = (s32)w >> 20; int schreibt = 1, nx = i + 1;
        switch (op) {
        case 0x37: v = w & 0xfffff000u; break;
        case 0x13: { u32 k = (u32)im; switch (f) { case 0: v = a + k; break; case 1: v = a << (k & 31); break; case 2: v = (s32)a < im; break; case 3: v = a < k; break; case 4: v = a ^ k; break; case 5: v = k & 0x400 ? (u32)((s32)a >> (k & 31)) : a >> (k & 31); break; case 6: v = a | k; break; default: v = a & k; } break; }
        case 0x33: if (w >> 25 == 1) v = f == 3 ? (u32)((uint64_t)a * b >> 32) : a * b; else switch (f) { case 0: v = w >> 30 ? a - b : a + b; break; case 1: v = a << (b & 31); break; case 2: v = (s32)a < (s32)b; break; case 3: v = a < b; break; case 4: v = a ^ b; break; case 5: v = a >> (b & 31); break; case 6: v = a | b; break; default: v = a & b; } break;
        case 0x03: v = lies(s, a + (u32)im, 1 << (f & 3)); if (f == 0) v = (u32)(s32)(int8_t)v; if (f == 1) v = (u32)(s32)(s16)v; break;
        case 0x23: { u32 z_ = a + (u32)(((s32)w >> 25 << 5) | (s32)d); for (int k = 0; k < 1 << f; k++) s->m[(z_ + (u32)k) % SP_N] = (u8)(b >> 8 * k); schreibt = 0; break; }
        case 0x63: { int j = f == 0 ? a == b : f == 1 ? a != b : f == 4 ? (s32)a < (s32)b : f == 5 ? (s32)a >= (s32)b : f == 6 ? a < b : a >= b; schreibt = 0; if (j) { nx = i + sprungweite(w) / 4; if (nx >= n) { s->ende = nx; return; } } break; }
        case 0x6F: for (int k = 5; k < 8; k++) s->r[k] = s->r[k] * 7 + 1; for (int k = 0; k < 8; k++) s->m[(s->r[8] + (u32)k * 4) % SP_N] ^= 0x55; schreibt = 0; break;      /* steht fuer einen Ruf */
        default: abort(); }
        if (schreibt && d) s->r[d] = v; i = nx; }
    s->ende = n; }
static u32 benc(int c, int a, int b, s32 o){ u32 u = (u32)o; return (u >> 12 & 1) << 31 | (u >> 5 & 63) << 25 | (u32)b << 20 | (u32)a << 15 | (u32)c << 12 | (u >> 1 & 15) << 8 | (u >> 11 & 1) << 7 | 0x63; }
int main(int na, char **v){
    static u32 c[128], alt[128]; static Zst a, b; u32 faelle = na > 1 ? (u32)atoi(v[1]) : 100000, falsch = 0; uint64_t weg = 0, alle = 0, kopie = 0;
    static const u8 R[] = { 5, 6, 7, 8, 9, 10, 11, 12 }; static const s32 K[] = { 0, 1, 4, -4, 8, 24, 255, -256 }; static const u32 H[] = { 0xFFFF0000u, 0x1000, 0x10D0D000u, 0 };
#define REG() (zu() % 12 ? R[zu() % 8] : 0)
    for (u32 x = 0; x < faelle; x++) { int n = 8 + (int)(zu() % 90); n_marke = 0;
        for (int i = 0; i < n; i++) { u32 t = zu() % 100, d = (u32)REG(), s = (u32)REG(), q = (u32)REG(); s32 k = K[zu() % 8], o = (s32)(zu() % 12) - 4;
            if (t < 14) { c[i] = H[zu() % 4] | d << 7 | 0x37; if (zu() & 1 && i + 1 < n) c[++i] = (u32)k << 20 | d << 15 | d << 7 | 0x13; }
            else if (t < 32) { static const u8 F[] = { 0, 0, 0, 1, 2, 3, 4, 5, 6, 7 }; u32 f = F[zu() % 10]; if (f == 1 || f == 5) k = (s32)((zu() & 3) * 8 | (f == 5 ? (zu() & 1) << 10 : 0)); c[i] = (u32)k << 20 | s << 15 | f << 12 | d << 7 | 0x13; }
            else if (t < 48) { u32 f = zu() & 7, h = f ? (zu() & 3) == 0 && (f == 3) ? 1 : 0 : zu() % 3 == 0 ? 32 : 0; c[i] = h << 25 | q << 20 | s << 15 | f << 12 | d << 7 | 0x33; }
            else if (t < 72) { static const u8 F[] = { 2, 2, 2, 0, 1, 4, 5 }; c[i] = (u32)o << 20 | s << 15 | (u32)F[zu() % 7] << 12 | d << 7 | 3; }
            else if (t < 86) { u32 f = zu() % 3; c[i] = (u32)(o >> 5 & 127) << 25 | q << 20 | s << 15 | f << 12 | (u32)(o & 31) << 7 | 0x23; }
            else if (t < 98) { s32 nach = zu() % 3 ? n - i + (s32)(zu() % 4) : 1 + (s32)(zu() % (u32)(n - i)); static const u8 F[] = { 0, 1, 4, 5, 6, 7 }; c[i] = benc(F[zu() % 6], (int)s, (int)q, nach * 4); if (nach < n - i && zu() & 1) marke[n_marke++] = c + i + nach; }
            else c[i] = 0x100000EFu | (zu() & 0) ; }
        memcpy(alt, c, sizeof c); saeubern(c, c + n); alle += (u32)n; for (int i = 0; i < n; i++) if (c[i] != alt[i]) { if (c[i] == LUECKE) weg++; else kopie++; }
        for (int l = 0; l < 4; l++) { for (int i = 0; i < 32; i++) a.r[i] = zu() & (zu() & 1 ? 0xffffffffu : 63); a.r[0] = 0; if (!l) a.r[9] = a.r[10] + 4; for (u32 i = 0; i < SP_N; i += 4) { u32 w = zu(); memcpy(a.m + i, &w, 4); } b = a; lauf(alt, n, &a); lauf(c, n, &b);
            if (a.ende != b.ende || memcmp(a.r, b.r, sizeof a.r) || memcmp(a.m, b.m, SP_N)) { if (falsch++ < 5) printf("FALSCH Fall %u, Ende %d/%d\n", x, a.ende, b.ende); break; } } }
    printf("%u Faelle, %u falsch; %llu Befehle, %llu gestrichen, %llu zu Kopien\n", faelle, falsch, (unsigned long long)alle, (unsigned long long)weg, (unsigned long long)kopie); return falsch != 0; }
