/* SPDX-License-Identifier: GPL-3.0-or-later */
/* x86.h - Decoder und Zustand fuer flachen 32-Bit-Code (DOS/4GW, i486 + x87) */
#ifndef X86_H
#define X86_H
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS, FS, GS };
#define LO 0x400000u                                /* Programm im Gastspeicher */
#define N_IP 0x59000u                               /* Laenge des Codeobjekts, aufgerundet */
#define STUB 0xF0000u                               /* Unterbrechungen, die niemand umgeleitet hat: je 4 Byte */
#ifdef __riscv
typedef float FT;                                   /* der Pocket rechnet x87 mit einfacher Genauigkeit */
#else
typedef double FT;
#endif
typedef struct {
    u32 r[8], ip; u32 cf, of, res, af; u32 df;      /* res: letztes Ergebnis, vorzeichenrichtig auf 32 Bit erweitert (Z, S, P) */
    u32 iff;                                        /* Unterbrechungen erlaubt */
    u32 sb[6]; u16 s[6];                            /* Segmente ES CS SS DS FS GS: Basis und Selektor; CS, SS, DS sind immer flach */
    FT st[8]; u32 top; u16 fcw, fsw;            /* fsw nur C0..C3 */
    u64 n; s32 left;                                /* Uebersetzer: Rueckspruenge in Schleifen, bis der Hauptlauf drankommt */
    u32 nach;                                       /* Uebersetzer: Platz in einer Sprungtafel, der auf seinen Eintrag wartet */
    u32 rk[256];                                    /* Uebersetzer: eigene Ruecksprungadressen, nach Stapelplatz */
} Cpu;
typedef struct { u32 ip; u8 len, op, esc, mod, reg, rm, mem, osz, rep, seg, sc, a16; s8 base, idx; s32 disp; u32 imm, imm2; } In;
extern Cpu cpu; extern u8 *gm;                      /* Gastspeicher: Adresse a liegt bei gm + a */
void dec(In *d, u32 ip);
int cpu_step(void);                                 /* 1 = Befehl ausgefuehrt, 0 = Adresse ausserhalb des Programms */
void cpu_int(int n);                                /* Unterbrechung an das Programm oder an dos.c */
void cpu_seg(int i, u32 sel);
u32 get_flags(void); void set_flags(u32 f);
#ifndef __riscv
void code_neu(u32 a);                               /* das Programm aendert eigene Befehle: zerlegte Fassung vergessen */
#define LOGW(a) do { if ((a) - LO < N_IP) code_neu(a); } while (0)
#elif defined JIT_PRUEF || defined SCHREIBER
void log_w(u32 a);
#define LOGW(a) log_w(a)
#else
#define LOGW(a) (void)0
#endif
static inline u32 r32(u32 a){ u32 v; memcpy(&v, gm + a, 4); return v; }
static inline u32 r16(u32 a){ u16 v; memcpy(&v, gm + a, 2); return v; }
static inline u32 r8(u32 a){ return gm[a]; }
static inline void w32(u32 a, u32 v){ LOGW(a); memcpy(gm + a, &v, 4); }
static inline void w16(u32 a, u32 v){ LOGW(a); u16 x = (u16)v; memcpy(gm + a, &x, 2); }
static inline void w8(u32 a, u32 v){ LOGW(a); gm[a] = (u8)v; }
#endif
