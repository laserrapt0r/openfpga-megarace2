/* SPDX-License-Identifier: GPL-3.0-or-later */
/* interp.c - Referenz-Interpreter. x87 mit double: am PC; auf dem Pocket float. */
#include "x86.h"
#include "dos.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
Cpu cpu; u8 *gm;
#define R cpu.r
static u32 g8(int i){ return i < 4 ? R[i] & 255 : R[i-4] >> 8 & 255; }
static void p8(int i, u32 v){ if (i < 4) R[i] = (R[i] & ~255u) | (v & 255); else R[i-4] = (R[i-4] & ~0xFF00u) | (v & 255) << 8; }
static inline u32 ea(const In *d){ u32 a = (u32)d->disp; if (d->base >= 0) a += R[d->base]; if (d->idx >= 0) a += R[d->idx] << d->sc; a += d->seg ? cpu.sb[d->seg - 1] : d->base == SP || d->base == BP ? 0 : cpu.sb[DS]; return a; }
static u32 sx(u32 v, int z){ return z == 1 ? (u32)(s32)(s8)v : z == 2 ? (u32)(s32)(s16)v : v; }
static u32 msk(int z){ return z == 1 ? 255 : z == 2 ? 65535 : ~0u; }
#ifdef ANALYSE                                      /* je Codeadresse: Zahl der Ausfuehrungen, unausgerichtete Zugriffe, Segmente mit Basis, Aenderungen am Code */
u32 an_n[N_IP], an_sch[N_IP], an_ung[N_IP], an_seg[N_IP], an_pat[N_IP], an_df[N_IP], an_std; static u32 an_ip;
#define ANZ(a, z) do { if (((a) & ((u32)(z) - 1)) && an_ip - LO < N_IP) an_sch[an_ip - LO]++, an_ung[an_ip - LO] += (a) & 1; } while (0)
#else
#define ANZ(a, z) (void)0
#endif
static u32 rd(u32 a, int z){ ANZ(a, z); return z == 1 ? r8(a) : z == 2 ? r16(a) : r32(a); }
static void wr(u32 a, u32 v, int z){ ANZ(a, z); if (z == 1) w8(a, v); else if (z == 2) w16(a, v); else w32(a, v); }
static u32 gr(int i, int z){ return z == 1 ? g8(i) : z == 2 ? R[i] & 65535 : R[i]; }
static void pr(int i, u32 v, int z){ if (z == 1) p8(i, v); else if (z == 2) R[i] = (R[i] & 0xFFFF0000) | (v & 65535); else R[i] = v; }
static void push(u32 v){ R[SP] -= 4; w32(R[SP], v); } static u32 pop(void){ u32 v = r32(R[SP]); R[SP] += 4; return v; }
static u32 alu(int o, u32 a, u32 b, int z){
    u32 m = msk(z), t, s = 8 * z - 1; a &= m; b &= m;
    switch (o) {
    case 0: case 2: { u32 c = o == 2 ? cpu.cf : 0; u64 w = (u64)a + b + c; t = (u32)w & m; cpu.cf = (u32)(w >> (8 * z)) & 1; cpu.of = (~(a ^ b) & (a ^ t)) >> s & 1; cpu.af = (a ^ b ^ t) >> 4 & 1; break; }
    case 3: case 5: case 7: { u32 c = o == 3 ? cpu.cf : 0; t = (a - b - c) & m; cpu.cf = (u64)a < (u64)b + c; cpu.of = ((a ^ b) & (a ^ t)) >> s & 1; cpu.af = (a ^ b ^ t) >> 4 & 1; break; }
    case 1: t = a | b; goto lg; case 4: t = a & b; goto lg; default: t = a ^ b; lg: cpu.cf = cpu.of = cpu.af = 0; }
    cpu.res = sx(t, z); return t; }
static int cond(int c){ int v; switch (c >> 1) { case 0: v = cpu.of; break; case 1: v = cpu.cf; break; case 2: v = !cpu.res; break; case 3: v = cpu.cf || !cpu.res; break; case 4: v = cpu.res >> 31; break;
    case 5: v = !(__builtin_popcount(cpu.res & 255) & 1); break; case 6: v = (cpu.res >> 31) != cpu.of; break; default: v = !cpu.res || (cpu.res >> 31) != cpu.of; } return v ^ (c & 1); }
u32 get_flags(void){ return cpu.cf | 2 | (u32)cond(10) << 2 | cpu.af << 4 | (u32)!cpu.res << 6 | (cpu.res >> 31) << 7 | cpu.df << 10 | cpu.of << 11 | (cpu.iff ? 0x200 : 0); }
void set_flags(u32 f){ cpu.iff = f >> 9 & 1;  cpu.cf = f & 1; cpu.of = f >> 11 & 1; cpu.df = f >> 10 & 1; cpu.af = f >> 4 & 1; cpu.res = f & 64 ? 0 : f & 128 ? 0x80000001u ^ (f & 4 ? 1u ^ 0u : 0) : (f & 4 ? 3 : 1); if (!(f & 64) && (f & 128)) cpu.res = 0x80000000u | (f & 4 ? 3 : 1); }
static u32 shift(int o, u32 a, u32 n, int z){
    u32 b = 8 * (u32)z, m = msk(z), t; n &= 31; if (!n) return a & m; a &= m;
    switch (o) {
    case 0: n &= b - 1; t = n ? (a << n | a >> (b - n)) & m : a; cpu.cf = t & 1; cpu.of = (t >> (b - 1) ^ cpu.cf) & 1; return t;
    case 1: n &= b - 1; t = n ? (a >> n | a << (b - n)) & m : a; cpu.cf = t >> (b - 1) & 1; cpu.of = (t >> (b - 1) ^ t >> (b - 2)) & 1; return t;
    case 2: t = a; for (n %= b + 1; n; n--) { u32 c = t >> (b - 1) & 1; t = (t << 1 | cpu.cf) & m; cpu.cf = c; } cpu.of = (t >> (b - 1) ^ cpu.cf) & 1; return t;
    case 3: t = a; for (n %= b + 1; n; n--) { u32 c = t & 1; t = (t >> 1 | cpu.cf << (b - 1)) & m; cpu.cf = c; } cpu.of = (t >> (b - 1) ^ t >> (b - 2)) & 1; return t;
    case 5: cpu.cf = n <= b ? a >> (n - 1) & 1 : 0; t = n < b ? a >> n : 0; cpu.of = a >> (b - 1); break;
    case 7: { s32 s = (s32)sx(a, z); cpu.cf = (u32)(s >> (n - 1)) & 1; t = (u32)(s >> n) & m; cpu.of = 0; break; }
    default: cpu.cf = n <= b ? a >> (b - n) & 1 : 0; t = n < b ? a << n & m : 0; cpu.of = (t >> (b - 1) ^ cpu.cf) & 1; }
    cpu.res = sx(t, z); return t; }
/* --- x87 --- */
#ifdef __riscv                        /* gleiche Winkelfunktionen wie der Uebersetzer */
extern float jit_sc(float x, int co), jit_atan2(float y, float x);
#define SIN(x) jit_sc(x, 0)
#define COS(x) jit_sc(x, 1)
#define ATAN2(y, x) jit_atan2(y, x)
#else
#define SIN(x) sin(x)
#define COS(x) cos(x)
#define ATAN2(y, x) atan2(y, x)
#endif
#define ST(i) cpu.st[(cpu.top + (i)) & 7]
int einfach;                                        /* 1: alles auf einfache Genauigkeit runden (Versuch fuer den Pocket) */
#ifdef __riscv
#define pc(v) (v)
#else
static double pc(double v){ return einfach || !(cpu.fcw & 0x300) ? (double)(float)v : v; }
#endif
static void fpush(FT v){ if (einfach) v = (float)v; cpu.top = (cpu.top - 1) & 7; cpu.st[cpu.top] = v; } static FT fpop(void){ FT v = ST(0); cpu.top = (cpu.top + 1) & 7; return v; }
static double rnd(double v){ switch (cpu.fcw >> 10 & 3) { case 0: return nearbyint(v); case 1: return floor(v); case 2: return ceil(v); default: return trunc(v); } }
static void fcmp(FT a, FT b){ cpu.fsw &= ~0x4700; if (a != a || b != b) cpu.fsw |= 0x4500; else if (a < b) cpu.fsw |= 0x100; else if (a == b) cpu.fsw |= 0x4000; }
static FT far(int o, FT a, FT b){ switch (o) { case 0: return pc(a + b); case 1: return pc(a * b); case 4: return pc(a - b); case 5: return pc(b - a); case 6: return pc(a / b); case 7: return pc(b / a); } return a; }
static FT rf(u32 a){ ANZ(a, 4); float v; memcpy(&v, gm + a, 4); return v; } static double rdd(u32 a){ ANZ(a, 4); double v; memcpy(&v, gm + a, 8); return v; }
static void wf(u32 a, double x){ ANZ(a, 4); LOGW(a); float v = (float)x; memcpy(gm + a, &v, 4); } static void wd(u32 a, double v){ ANZ(a, 4); LOGW(a); memcpy(gm + a, &v, 8); }
static double rt(u32 a){ u64 m; memcpy(&m, gm + a, 8); u32 e = r16(a + 8); double v = ldexp((double)m, (int)(e & 0x7FFF) - 16383 - 63); return e & 0x8000 ? -v : v; }
static void wt(u32 a, double x){ LOGW(a); LOGW(a + 4); int e = 0; u64 m = 0; u32 s = signbit(x) ? 0x8000 : 0; if (x != 0) { double f = frexp(fabs(x), &e); m = (u64)ldexp(f, 64); e += 16382; } memcpy(gm + a, &m, 8); w16(a + 8, s | (u32)e); }
static void fist(u32 a, int z){ double v = rnd(ST(0)); if (z == 8) { LOGW(a); s64 q = v >= 9.2233720368547758e18 || v < -9.2233720368547758e18 || v != v ? INT64_MIN : (s64)v; memcpy(gm + a, &q, 8); }
    else if (z == 4) w32(a, v >= 2147483648.0 || v < -2147483648.0 || v != v ? 0x80000000u : (u32)(s32)v); else w16(a, v >= 32768 || v < -32768 || v != v ? 0x8000 : (u32)(s32)v); }
static int fpu(const In *d){
    int o = d->op & 7, g = d->reg, i = d->rm;
    if (d->mem) { u32 a = ea(d); switch (o << 3 | g) {
        case 0 ... 7: case 32 ... 39: case 16 ... 23: case 48 ... 55: { FT b = o == 0 ? rf(a) : o == 4 ? (FT)rdd(a) : o == 2 ? (FT)(s32)r32(a) : (FT)(s16)r16(a); if (g == 2 || g == 3) { fcmp(ST(0), b); if (g == 3) fpop(); } else ST(0) = far(g, ST(0), b); return 1; }
        case 8: fpush(rf(a)); return 1; case 10: wf(a, ST(0)); return 1; case 11: wf(a, ST(0)); fpop(); return 1;
        case 13: cpu.fcw = (u16)r16(a); return 1; case 15: w16(a, cpu.fcw); return 1;
        case 24: fpush((FT)(s32)r32(a)); return 1; case 26: fist(a, 4); return 1; case 27: fist(a, 4); fpop(); return 1; case 29: fpush(rt(a)); return 1; case 31: wt(a, ST(0)); fpop(); return 1;
        case 40: fpush(rdd(a)); return 1; case 42: wd(a, ST(0)); return 1; case 43: wd(a, ST(0)); fpop(); return 1; case 47: w16(a, cpu.fsw | cpu.top << 11); return 1;
        case 46: w32(a, cpu.fcw); w32(a + 4, cpu.fsw | cpu.top << 11); w32(a + 8, 0xFFFF); for (u32 k = 0; k < 8; k++) wt(a + 28 + 10 * k, ST(k)); cpu.fcw = 0x37F; cpu.fsw = 0; cpu.top = 0; return 1;      /* fsave */
        case 44: cpu.fcw = (u16)r16(a); cpu.fsw = (u16)(r16(a + 4) & 0x4700); cpu.top = r16(a + 4) >> 11 & 7; for (u32 k = 0; k < 8; k++) ST(k) = (FT)rt(a + 28 + 10 * k); return 1;                       /* frstor */
        case 56: fpush((FT)(s16)r16(a)); return 1; case 58: fist(a, 2); return 1; case 59: fist(a, 2); fpop(); return 1; case 61: { s64 q; memcpy(&q, gm + a, 8); fpush((FT)q); return 1; } case 63: fist(a, 8); fpop(); return 1; } return 0; }
    switch (o) {
    case 0: if (g == 2 || g == 3) { fcmp(ST(0), ST(i)); if (g == 3) fpop(); } else ST(0) = far(g, ST(0), ST(i)); return 1;
    case 4: case 6: if (g == 3 && o == 6) { fcmp(ST(0), ST(1)); fpop(); fpop(); return 1; } if (g == 2 || g == 3) return 0;
        { static const u8 k[8] = { 0, 1, 2, 3, 5, 4, 7, 6 }; FT a = ST(i), b = ST(0); ST(i) = far(k[g], a, b); if (o == 6) fpop(); return 1; }     /* DC/DE: SUBR/SUB vertauscht kodiert */
    case 1: switch (g << 3 | i) {
        case 0 ... 7: fpush(ST(i)); return 1; case 8 ... 15: { double t = ST(0); ST(0) = ST(i); ST(i) = t; return 1; } case 16: return 1;
        case 32: ST(0) = -ST(0); return 1; case 33: ST(0) = fabs(ST(0)); return 1; case 36: fcmp(ST(0), 0); return 1;
        case 37: { double v = ST(0); cpu.fsw &= ~0x4700; if (signbit(v)) cpu.fsw |= 0x200; if (v != v) cpu.fsw |= 0x100; else if (isinf(v)) cpu.fsw |= 0x500; else if (v == 0) cpu.fsw |= 0x4000; else cpu.fsw |= 0x400; return 1; }
        case 40: fpush(1); return 1; case 41: fpush(3.3219280948873623); return 1; case 42: fpush(1.4426950408889634); return 1; case 43: fpush(M_PI); return 1; case 44: fpush(0.30102999566398120); return 1; case 45: fpush(M_LN2); return 1; case 46: fpush(0); return 1;
        case 48: ST(0) = exp2(ST(0)) - 1; return 1; case 49: { double x = fpop(); ST(0) *= log2(x); return 1; } case 50: ST(0) = tan(ST(0)); fpush(1); cpu.fsw &= ~0x400; return 1; case 51: { FT x = fpop(); ST(0) = (FT)ATAN2(ST(0), x); return 1; }
        case 56: ST(0) = fmod(ST(0), ST(1)); cpu.fsw &= ~0x400; return 1; case 58: ST(0) = sizeof(FT) == 4 ? (FT)sqrtf((float)ST(0)) : (FT)pc(sqrt(ST(0))); return 1; case 60: ST(0) = rnd(ST(0)); return 1; case 61: ST(0) = ldexp(ST(0), (int)trunc(ST(1))); return 1;
        case 62: ST(0) = (FT)SIN(ST(0)); cpu.fsw &= ~0x400; return 1; case 63: ST(0) = (FT)COS(ST(0)); cpu.fsw &= ~0x400; return 1; } return 0;
    case 2: if (g == 5 && i == 1) { fcmp(ST(0), ST(1)); fpop(); fpop(); return 1; } return 0;
    case 3: if (g == 4 && (i == 2 || i == 3)) { if (i == 3) { cpu.fcw = 0x37F; cpu.fsw = 0; cpu.top = 0; } else cpu.fsw = 0; return 1; } return 0;
    case 5: if (g == 0) return 1; if (g == 2) { ST(i) = ST(0); return 1; } if (g == 3) { ST(i) = ST(0); fpop(); return 1; } if (g == 4 || g == 5) { fcmp(ST(0), ST(i)); if (g == 5) fpop(); return 1; } return 0;
    case 7: if (g == 4 && i == 0) { R[AX] = (R[AX] & 0xFFFF0000) | cpu.fsw | cpu.top << 11; return 1; } } return 0; }
static void schlecht(const In *d){ plat_log("unbekannter Befehl bei %x:", d->ip); for (int k = 0; k < 12; k++) plat_log(" %02x", gm[d->ip + k]); plat_log(" (n=%llu)\n", (unsigned long long)cpu.n);
    for (u32 q = R[SP], k = 0; k < 14 && q < R[SP] + 4000; q += 4) { u32 v = r32(q); if (v - LO < N_IP) plat_log(" %x", (unsigned)v), k++; } plat_log("\n"); plat_ende(4); }
static void strop(const In *d, int z){
    int o = d->op & 0xFE; u32 st = cpu.df ? (u32)-z : (u32)z; int cmp = o == 0xA6 || o == 0xAE; u32 eb = cpu.sb[ES], sg = cpu.sb[d->seg ? d->seg - 1 : DS];
    if (d->rep && !R[CX]) return;
#if !defined JIT_PRUEF && !defined OHNE_BLOCK
    /* lange Kopien am Stueck (das Menue kopiert so 45 KB je Bild in 16-Bit-Schritten). Ueberschreibt die Kopie Quelle, die sie noch lesen muss, bleibt es beim Einzelschritt: So wiederholen sich Muster */
    if (o == 0xA4 && d->rep && !cpu.df && R[CX] < GAST_ALLES / 4) { u32 n = R[CX] * (u32)z, q = R[SI] + sg, a = R[DI] + eb; if (a - q >= n && a < GAST_ALLES - n && q < GAST_ALLES - n) { memmove(gm + a, gm + q, n); R[SI] += n; R[DI] += n; R[CX] = 0; return; } }
#endif
    do { switch (o) { case 0xA4: wr(R[DI] + eb, rd(R[SI] + sg, z), z); R[SI] += st; R[DI] += st; break; case 0xAA: wr(R[DI] + eb, R[AX], z); R[DI] += st; break; case 0xAC: pr(AX, rd(R[SI] + sg, z), z); R[SI] += st; break;
         case 0xAE: alu(7, R[AX], rd(R[DI] + eb, z), z); R[DI] += st; break; default: alu(7, rd(R[SI] + sg, z), rd(R[DI] + eb, z), z); R[SI] += st; R[DI] += st; }
         if (!d->rep) break; R[CX]--; if (cmp && (!cpu.res) != (d->rep == 0xF3)) break; } while (R[CX]); }
#ifndef __riscv
static In *merk[N_IP + 16];
void code_neu(u32 a){ for (u32 i = 0; i < 16; i++) { u32 k = a - LO + 3; if (k >= i) { k -= i; if (merk[k]) {
#ifdef ANALYSE
        if (i && k + merk[k]->len > a - LO) an_pat[k] = a - LO - k + 1;
#endif
        free(merk[k]); merk[k] = 0; } } } }
#endif
void cpu_seg(int s, u32 sel){ cpu.s[s] = (u16)sel; cpu.sb[s] = dos_basis(sel); }
void cpu_int(int n){
    u32 off; u16 sel; if (!dos_vektor(n, &sel, &off)) { dos_int(n); return; }
    push(get_flags()); push(cpu.s[CS]); push(cpu.ip); cpu.iff = 0; cpu.ip = off + dos_basis(sel); }
static int stub(u32 ip){                            /* das Programm springt einen Vektor an, der ihm nie gehoert hat */
    if (ip == VOR_ENDE) { hw_warten(); return 0; }
    if (ip - STUB >= 1024) return 0;
    cpu.n++; u32 r = pop(); pop(); u32 f = pop(); cpu.ip = r; set_flags(f); dos_int((int)(ip - STUB) >> 2); return 1; }
int cpu_step(void){
    u32 ip = cpu.ip; if (ip - LO >= N_IP) return stub(ip);
#ifdef __riscv
    /* zerlegte Befehle merken, solange ihre Bytes dieselben sind (verglichen werden vier ausgerichtete Worte, das sind mindestens 13 Byte) */
    static struct { In d; u32 w[4]; } mk[256]; u32 h = (ip ^ ip >> 8) & 255; In *d = &mk[h].d; const u32 *q = (const u32 *)(const void *)(gm + (ip & ~3u));
    if (d->ip != ip || mk[h].w[0] != q[0] || mk[h].w[1] != q[1] || mk[h].w[2] != q[2] || mk[h].w[3] != q[3] || d->len > 12) { dec(d, ip); for (int i = 0; i < 4; i++) mk[h].w[i] = q[i]; }
#else
    In *d = merk[ip - LO]; if (!d) { d = malloc(sizeof *d); dec(d, ip); merk[ip - LO] = d; }
#endif
    u32 a = 0, nip = ip + d->len; int op = d->op, z = op & 1 ? d->osz : 1; cpu.n++; cpu.ip = nip;
    if (d->a16 && op != 0xE3) schlecht(d);
#ifdef ANALYSE
    an_ip = ip; an_n[ip - LO]++; if (d->mem) { int g = d->seg ? d->seg - 1 : d->base == SP || d->base == BP ? SS : DS; if (cpu.sb[g]) an_seg[ip - LO] |= 1u << g; }
    if (!d->esc && ((op >= 0xA4 && op <= 0xA7) || (op >= 0xAA && op <= 0xAF))) { if (cpu.sb[ES]) an_seg[ip - LO] |= 1; if (cpu.sb[DS]) an_seg[ip - LO] |= 8; if (cpu.df) an_df[ip - LO]++; }
#endif
    if (d->mem) a = ea(d);
#define RM(z_) (d->mem ? rd(a, z_) : gr(d->rm, z_))
#define WM(v_, z_) do { if (d->mem) wr(a, v_, z_); else pr(d->rm, v_, z_); } while (0)
    if (d->esc) {
        if ((op & 0xF0) == 0x80) { if (cond(op & 15)) cpu.ip = d->imm; return 1; }
        if ((op & 0xF0) == 0x90) { WM((u32)cond(op & 15), 1); return 1; }
        switch (op) {
        case 0x0B: haken((int)d->imm); return 1;
        case 0xB6: pr(d->reg, RM(1), d->osz); return 1; case 0xB7: R[d->reg] = RM(2); return 1; case 0xBE: pr(d->reg, sx(RM(1), 1), d->osz); return 1; case 0xBF: R[d->reg] = sx(RM(2), 2); return 1;
        case 0xAF: { s64 v = (s64)(s32)sx(gr(d->reg, d->osz), d->osz) * (s32)sx(RM(d->osz), d->osz); pr(d->reg, (u32)v, d->osz); cpu.cf = cpu.of = v != (s64)(s32)sx((u32)v, d->osz); return 1; }
        case 0xA4: case 0xA5: case 0xAC: case 0xAD: { u32 n = (op & 1 ? R[CX] : d->imm) & 31, x = RM(4), y = R[d->reg], t; if (!n) return 1; if (op < 0xA8) { t = x << n | y >> (32 - n); cpu.cf = x >> (32 - n) & 1; } else { t = x >> n | y << (32 - n); cpu.cf = x >> (n - 1) & 1; } cpu.of = (t ^ x) >> 31; cpu.res = t; WM(t, 4); return 1; }
        case 0xA3: case 0xAB: case 0xB3: case 0xBA: { u32 b = op == 0xBA ? d->imm : R[d->reg]; int k = op == 0xBA ? d->reg & 3 : op >> 3 & 3; if (d->mem && op != 0xBA) a += (u32)((s32)b >> 5) * 4; b &= 31; u32 x = RM(4); cpu.cf = x >> b & 1; if (k == 1) WM(x | 1u << b, 4); if (k == 2) WM(x & ~(1u << b), 4); if (k == 3) WM(x ^ 1u << b, 4); return 1; }
        case 0xBC: { u32 x = RM(4); cpu.res = x; if (x) R[d->reg] = (u32)__builtin_ctz(x); return 1; } case 0xBD: { u32 x = RM(4); cpu.res = x; if (x) R[d->reg] = 31 - (u32)__builtin_clz(x); return 1; }
        case 0xB2: case 0xB4: case 0xB5: cpu_seg(op == 0xB2 ? SS : op == 0xB4 ? FS : GS, r16(a + 4)); R[d->reg] = r32(a); return 1;
        case 0xA0: case 0xA8: push(cpu.s[op == 0xA0 ? FS : GS]); return 1; case 0xA1: case 0xA9: { u32 v = pop(); cpu_seg(op == 0xA1 ? FS : GS, v & 0xFFFF); return 1; }
        case 0xC8 ... 0xCF: R[op & 7] = __builtin_bswap32(R[op & 7]); return 1; }
        schlecht(d); }
    if (op < 0x40 && (op & 7) < 6) { int o = op >> 3; u32 t; switch (op & 7) { case 0: case 1: t = alu(o, RM(z), gr(d->reg, z), z); if (o != 7) WM(t, z); break; case 2: case 3: t = alu(o, gr(d->reg, z), RM(z), z); if (o != 7) pr(d->reg, t, z); break; default: t = alu(o, R[AX], d->imm, z); if (o != 7) pr(AX, t, z); } return 1; }
    if (op >= 0xD8 && op <= 0xDF) { if (!fpu(d)) schlecht(d); return 1; }
    switch (op) {
    case 0x40 ... 0x4F: { u32 c = cpu.cf, t = alu(op & 8 ? 5 : 0, gr(op & 7, d->osz), 1, d->osz); cpu.cf = c; pr(op & 7, t, d->osz); return 1; }
    case 0x50 ... 0x57: if (d->osz == 2) { R[SP] -= 2; w16(R[SP], R[op & 7]); } else push(R[op & 7]); return 1; case 0x58 ... 0x5F: if (d->osz == 2) { u32 v = r16(R[SP]); R[SP] += 2; pr(op & 7, v, 2); } else R[op & 7] = pop(); return 1;
    case 0x60: { u32 s = R[SP]; for (int i = 0; i < 8; i++) push(i == SP ? s : R[i]); return 1; } case 0x61: for (int i = 7; i >= 0; i--) { u32 v = pop(); if (i != SP) R[i] = v; } return 1;
    case 0x68: case 0x6A: push(d->imm); return 1;
    case 0x69: case 0x6B: { s64 v = (s64)(s32)sx(RM(d->osz), d->osz) * (s32)sx(d->imm, d->osz); pr(d->reg, (u32)v, d->osz); cpu.cf = cpu.of = v != (s64)(s32)sx((u32)v, d->osz); return 1; }
    case 0x70 ... 0x7F: if (cond(op & 15)) cpu.ip = d->imm; return 1;
    case 0x80: case 0x81: case 0x83: { u32 t = alu(d->reg, RM(z), d->imm, z); if (d->reg != 7) WM(t, z); return 1; }
    case 0x84: case 0x85: alu(4, RM(z), gr(d->reg, z), z); return 1; case 0x86: case 0x87: { u32 t = RM(z), y = gr(d->reg, z); WM(y, z); pr(d->reg, t, z); return 1; }
    case 0x88: case 0x89: WM(gr(d->reg, z), z); return 1; case 0x8A: case 0x8B: pr(d->reg, RM(z), z); return 1; case 0x8D: pr(d->reg, a - (d->seg ? cpu.sb[d->seg - 1] : d->base == SP || d->base == BP ? 0 : cpu.sb[DS]), d->osz); return 1; case 0x8F: { u32 v = pop(); if (d->mem) a = ea(d); WM(v, 4); return 1; }
    case 0x06: case 0x0E: case 0x16: case 0x1E: push(cpu.s[op >> 3]); return 1; case 0x07: case 0x17: case 0x1F: { u32 v = pop(); cpu_seg(op >> 3, v & 0xFFFF); return 1; }
    case 0x8C: if (d->mem) wr(a, cpu.s[d->reg], 2); else pr(d->rm, cpu.s[d->reg], d->osz); return 1; case 0x8E: cpu_seg(d->reg, RM(2)); return 1;
    case 0xC4: case 0xC5: cpu_seg(op == 0xC4 ? ES : DS, r16(a + 4)); R[d->reg] = r32(a); return 1;
    case 0x9A: push(cpu.s[CS]); push(nip); cpu.ip = d->imm + dos_basis(d->imm2); return 1; case 0xEA: cpu.ip = d->imm + dos_basis(d->imm2); return 1;
    case 0xCA: case 0xCB: cpu.ip = pop(); pop(); R[SP] += op == 0xCA ? d->imm : 0; return 1;
    case 0xCD: cpu_int((int)d->imm & 255); return 1; case 0xCC: return 1;
    case 0xCF: { u32 r = pop(); pop(); u32 f = pop(); cpu.ip = r; set_flags(f); return 1; }
    case 0xE4: case 0xE5: pr(AX, io_in(d->imm & 255, z), z); return 1; case 0xEC: case 0xED: pr(AX, io_in(R[DX] & 0xFFFF, z), z); return 1;
    case 0xE6: case 0xE7: io_out(d->imm & 255, R[AX], z); return 1; case 0xEE: case 0xEF: io_out(R[DX] & 0xFFFF, R[AX], z); return 1;
    case 0xF4: hw_warten(); return 1;
    case 0x90: return 1; case 0x91 ... 0x97: { u32 t = R[AX]; pr(AX, R[op & 7], d->osz); pr(op & 7, t, d->osz); return 1; }
    case 0x98: if (d->osz == 2) pr(AX, sx(R[AX], 1), 2); else R[AX] = sx(R[AX], 2); return 1; case 0x99: if (d->osz == 2) pr(DX, R[AX] & 0x8000 ? 0xFFFF : 0, 2); else R[DX] = (u32)((s32)R[AX] >> 31); return 1;
    case 0x9B: return 1; case 0x9C: push(get_flags()); return 1; case 0x9D: set_flags(pop()); return 1; case 0x9E: { u32 df = cpu.df, of = cpu.of, iff = cpu.iff; set_flags(R[AX] >> 8 & 255); cpu.df = df; cpu.of = of; cpu.iff = iff; return 1; } case 0x9F: pr(AX, (R[AX] & 255) | (get_flags() & 255) << 8, 2); return 1;
    case 0xA0: case 0xA1: pr(AX, rd(a, z), z); return 1; case 0xA2: case 0xA3: wr(a, R[AX], z); return 1;
    case 0xA4 ... 0xA7: case 0xAA ... 0xAF: strop(d, z); return 1; case 0xA8: case 0xA9: alu(4, R[AX], d->imm, z); return 1;
    case 0xB0 ... 0xB7: p8(op & 7, d->imm); return 1; case 0xB8 ... 0xBF: pr(op & 7, d->imm, d->osz); return 1;
    case 0xC0: case 0xC1: WM(shift(d->reg, RM(z), d->imm, z), z); return 1; case 0xD0: case 0xD1: WM(shift(d->reg, RM(z), 1, z), z); return 1; case 0xD2: case 0xD3: WM(shift(d->reg, RM(z), R[CX] & 255, z), z); return 1;
    case 0xC2: cpu.ip = pop(); R[SP] += d->imm; return 1; case 0xC3: cpu.ip = pop(); return 1; case 0xC6: case 0xC7: WM(d->imm, z); return 1;
    case 0xC8: push(R[BP]); R[BP] = R[SP]; R[SP] -= d->imm2; return 1; case 0xC9: R[SP] = R[BP]; R[BP] = pop(); return 1;
    case 0xD7: p8(AX, r8(R[BX] + (R[AX] & 255) + cpu.sb[d->seg ? d->seg - 1 : DS])); return 1;
    case 0xE0: case 0xE1: if (--R[CX] && (cpu.res == 0) == (op & 1)) cpu.ip = d->imm; return 1; case 0xE2: if (--R[CX]) cpu.ip = d->imm; return 1; case 0xE3: if (!(d->a16 ? R[CX] & 0xFFFF : R[CX])) cpu.ip = d->imm; return 1; case 0xE8: push(nip); cpu.ip = d->imm; return 1; case 0xE9: case 0xEB: cpu.ip = d->imm; return 1;
    case 0xF5: cpu.cf ^= 1; return 1; case 0xF8: cpu.cf = 0; return 1; case 0xF9: cpu.cf = 1; return 1; case 0xFC: cpu.df = 0; return 1; case 0xFD: cpu.df = 1; return 1; case 0xFA: cpu.iff = 0; return 1; case 0xFB: cpu.iff = 1; return 1;
    case 0xF6: case 0xF7: { u32 x = RM(z); switch (d->reg) { case 0: case 1: alu(4, x, d->imm, z); return 1; case 2: WM(~x, z); return 1; case 3: { u32 t = alu(5, 0, x, z); WM(t, z); return 1; }
        case 4: { u64 v = (u64)(R[AX] & msk(z)) * (x & msk(z)); if (z == 1) pr(AX, (u32)v, 2); else { pr(AX, (u32)v, z); pr(DX, (u32)(v >> (8 * z)), z); } cpu.cf = cpu.of = (v >> (8 * z)) != 0; return 1; }
        case 5: { s64 v = (s64)(s32)sx(R[AX], z) * (s32)sx(x, z); if (z == 1) pr(AX, (u32)v, 2); else { pr(AX, (u32)v, z); pr(DX, (u32)(v >> (8 * z)), z); } cpu.cf = cpu.of = v != (s64)(s32)sx((u32)v, z); return 1; }
        case 6: { if (!(x & msk(z))) schlecht(d); if (z == 4) { u64 v = (u64)R[DX] << 32 | R[AX]; R[AX] = (u32)(v / x); R[DX] = (u32)(v % x); } else if (z == 2) { u32 v = R[DX] << 16 | (R[AX] & 65535); pr(AX, v / x, 2); pr(DX, v % x, 2); } else { u32 v = R[AX] & 65535; pr(AX, (v / x & 255) | (v % x) << 8, 2); } return 1; }
        default: { s32 y = (s32)sx(x, z); if (!y) schlecht(d); if (z == 4) { s64 v = (s64)((u64)R[DX] << 32 | R[AX]); R[AX] = (u32)(v / y); R[DX] = (u32)(v % y); } else if (z == 2) { s32 v = (s32)(R[DX] << 16 | (R[AX] & 65535)); pr(AX, (u32)(v / y), 2); pr(DX, (u32)(v % y), 2); } else { s32 v = (s16)R[AX]; pr(AX, ((u32)(v / y) & 255) | (u32)(v % y) << 8, 2); } return 1; } } }
    case 0xFE: case 0xFF: { u32 c = cpu.cf, t; switch (d->reg) { case 0: t = alu(0, RM(z), 1, z); cpu.cf = c; WM(t, z); return 1; case 1: t = alu(5, RM(z), 1, z); cpu.cf = c; WM(t, z); return 1;
        case 2: t = RM(4); push(nip); cpu.ip = t; return 1; case 3: push(cpu.s[CS]); push(nip); cpu.ip = r32(a) + dos_basis(r16(a + 4)); return 1; case 4: cpu.ip = RM(4); return 1; case 5: cpu.ip = r32(a) + dos_basis(r16(a + 4)); return 1; case 6: push(RM(4)); return 1; } } }
    schlecht(d); return 0;
}
