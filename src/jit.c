/* SPDX-License-Identifier: GPL-3.0-or-later */
/* jit.c - uebersetzt flachen 32-Bit-x86-Code (i486 + x87) blockweise nach RV32IMF.
 *
 * Register: s0=&cpu s1=gm  s2..s9=EAX..EDI (ESP als fertiger Zeiger, also +gm)  s10,s11=Operanden fuer spaete Flags
 *           t3=CF t4=OF t5=letztes Ergebnis (Z,S,P)  t6=cpu.left  t0-t2,a0,a1 frei  a2-a7,ra: Zeigerspeicher im Block
 *           fs0..fs7 = x87-Register nach fester Platznummer; TOP ist beim Uebersetzen bekannt (Teil des Blockschluessels)
 * Flags entstehen erst, wenn sie jemand liest. x87 rechnet mit einfacher Genauigkeit.
 * Was hier fehlt, erledigt der Interpreter (cpu_step) als Einzelschritt.
 * DS und ES gelten als flach; haben sie eine Basis, uebernimmt der Hauptlauf mit dem Interpreter. FS und GS kosten je Zugriff eine Addition.
 * Rueckspruenge in Schleifen zaehlen cpu.left herunter: So kommen Zeitgeber und Tastatur auch in Warteschleifen durch. */
#ifdef __riscv
#include "jit.h"
#include "stellen.h"
#include "spruenge.h"
#include "dos.h"
#include <stddef.h>
#include <stdio.h>
/* Der Code liegt in einer Adressluecke des Gastes, die weder Programm noch Heap benutzen */
#ifndef CODE_WORDS
#define CODE_WORDS (0x300000 / 4)
#endif
#ifdef CODE_EIGEN
static u32 code[CODE_WORDS] __attribute__((aligned(64)));
#else
#define code ((u32 *)(gm + 0x00100000))       /* 3 MB unter dem Programm */
#endif
#ifndef CODE_VORAUS
#define CODE_VORAUS (CODE_WORDS * 15 / 16)      /* alles zusammen braucht rund 2,6 MB; der Rest bleibt fuer Bloecke mit belegtem FPU-Stapel */
#endif
static u32 tbl[N_IP];
#ifndef MAXI
#define MAXI 48
#endif
static u32 *cp;                                       /* tbl: x86-Adresse -> Code fuer TOP=0; andere TOP-Werte: tab8 */
#define N8 4096
static struct { u32 ip, top, c; } tab8[N8];
/* Sprungtafeln des Streckenfilm-Entpackers (jmp [Byte * 4 + N]): Hostadresse je Eintrag, statt die Tafel des Programms und fuer jedes Ziel eine
 * eigene Zeile von tbl in den Datencache zu holen. Diese Tafeln schreibt das Programm nie um (-DTAFEL_PRUEF prueft es); 0 = noch nicht belegt */
#define N_TAFEL 24
static u32 tafel[N_TAFEL][256] __attribute__((aligned(64))); static u32 tafel_n[N_TAFEL];
#ifdef TAFEL_PRUEF
static u32 tafel_ip[N_TAFEL][256];
#endif
static int n_tafel;
static int tafel_zu(u32 n){ for (int i = 0; i < n_tafel; i++) if (tafel_n[i] == n) return i; if (n_tafel == N_TAFEL) return -1; tafel_n[n_tafel] = n; return n_tafel++; }
static struct { u32 key, c; } flink[1024];            /* schneller Weg zu Bloecken mit TOP != 0: Schluessel ip * 8 + top */
static u32 *st_enter, *st_out, *st_disp8, *st_disp, *st_ruf, *st_d2f, *st_f2d, *st_leicht, *st_ftol, *st_div, *st_idiv;
u32 jit_kreise, jit_leerungen, jit_bloecke, jit_worte, jit_raus, jit_schritte, jit_ende, blk_zahl, jit_vor_n;
#define N_OFF 32768
static struct { u32 *w; u32 ip, top; s32 naechst; } offen[N_OFF]; static u32 *offen_b[N_OFF]; static u32 *kalt, *kalt_ende;   /* kalt: Aufrufe des Uebersetzers fuer noch unbekannte Ziele, abseits des laufenden Codes */
#define N_KALT 4096
 static int n_offen; static s32 neu_off[1024]; static int n_neu; static s32 off_frei = -1, off_kopf[1024];   /* offene Spruenge, je Ziel verkettet */
#define OFFH(ip) ((ip) * 2654435761u >> 22)
static u8 b_schief[N_IP / 8 + 1], b_stelle[N_IP / 8 + 1], b_gerade[N_IP / 8 + 1], b_kopf[N_IP / 8 + 1], b_nah[N_IP / 8 + 1], b_meist[N_IP / 8 + 1];        /* je Codeadresse ein Bit: greift unausgerichtet zu; wird vom Spiel geaendert; unausgerichtet, aber gerade; Ziel eines Rueckwaertssprungs */
#define BIT(f, ip) ((f)[((ip) - LO) >> 3] >> ((ip) & 7) & 1)
static struct { u32 c, ip; } karte[60000]; static int n_karte;
void jit_karte(void (*f)(u32 c, u32 ip)){ for (int i = 0; i < n_karte; i++) f(karte[i].c, karte[i].ip); }
u32 jit_x86(u32 pc){ u32 r = 0; for (int i = 0; i < n_karte; i++) if (karte[i].c <= pc) r = karte[i].ip; return r; }

enum { x0, ra, sp, gp, tp, t0, t1, t2, s0, s1, a0, a1, a2, a3, a4, a5, a6, a7, s2, s3, s4, s5, s6, s7, s8_, s9, s10, s11, t3, t4, t5, t6 };
enum { ft0, ft1, ft2 };
#define RX(i) (s2 + (i))
#define ZSP s6
static const u8 FPR[8] = { 8, 9, 18, 19, 20, 21, 22, 23 };
#define OFS(f) ((int)offsetof(Cpu, f))
/* Stapelplaetze, deren Wert noch in einem Gastregister steht: spart das Zuruecklesen gerade abgelegter Werte. Gefuehrt wird das hier, wo
 * jeder erzeugte Befehl vorbeikommt: Schreiben ins Register, ueberlappendes Ablegen und unbekannte Zeiger loeschen den Eintrag */
#define N_FW 6
static struct { int da, reg; s32 off; } fw[N_FW]; static int fw_n;
static void fw_leer(void){ for (int i = 0; i < N_FW; i++) fw[i].da = 0; }
static void fw_neu(int reg, s32 off){ fw[fw_n].da = 1; fw[fw_n].reg = reg; fw[fw_n].off = off; fw_n = (fw_n + 1) % N_FW; }
static int fest_zeiger(int r);
static void w(u32 i){ *cp++ = i; int op = (int)(i & 127), rd = (int)(i >> 7 & 31), a = (int)(i >> 15 & 31);
    if (op == 0x23 || op == 0x27) { s32 o = ((s32)i >> 25 << 5) | rd, z = 1 << (i >> 12 & 3); if (a != ZSP) { if (!fest_zeiger(a)) fw_leer(); return; }
        for (int k = 0; k < N_FW; k++) if (fw[k].da && fw[k].off < o + z && o < fw[k].off + 4) fw[k].da = 0; int v = (int)(i >> 20 & 31); if (op == 0x23 && z == 4 && v >= RX(0) && v <= RX(7) && v != ZSP) fw_neu(v, o); return; }
    if (op == 0x63 || op == 0x07 || (op == 0x53 && (i >> 28 & 15) < 10) || !rd) return;
    if (op == 0x6F || op == 0x67) { fw_leer(); return; }
    if (rd == ZSP) { if (op == 0x13 && a == ZSP && !(i >> 12 & 7)) { for (int k = 0; k < N_FW; k++) fw[k].off -= (s32)i >> 20; } else fw_leer(); return; }
    if (rd < RX(0) || rd > RX(7)) return; for (int k = 0; k < N_FW; k++) if (fw[k].reg == rd) fw[k].da = 0; }
static void R(int f7,int f3,int d,int a,int b,int op){ w((u32)f7<<25|(u32)b<<20|(u32)a<<15|(u32)f3<<12|(u32)d<<7|(u32)op); }
static void I(int f3,int d,int a,int im,int op){
    if (op == 3 && f3 == 2 && a == ZSP) { for (int k = 0; k < N_FW; k++) if (fw[k].da && fw[k].off == im) { if (d != fw[k].reg) w((u32)fw[k].reg << 15 | (u32)d << 7 | 0x13); return; }
        w((u32)(im & 0xfff) << 20 | (u32)a << 15 | 2u << 12 | (u32)d << 7 | 3u); if (d >= RX(0) && d <= RX(7) && d != ZSP) fw_neu(d, im); return; }
    w((u32)(im&0xfff)<<20|(u32)a<<15|(u32)f3<<12|(u32)d<<7|(u32)op); }
static void S(int f3,int v,int a,int im,int op){ w((u32)(im>>5&0x7f)<<25|(u32)v<<20|(u32)a<<15|(u32)f3<<12|(u32)(im&31)<<7|(u32)op); }
#define add(d,a,b) R(0,0,d,a,b,0x33)
#define sub(d,a,b) R(32,0,d,a,b,0x33)
#define sll(d,a,b) R(0,1,d,a,b,0x33)
#define srl(d,a,b) R(0,5,d,a,b,0x33)
#define sra(d,a,b) R(32,5,d,a,b,0x33)
#define sltu(d,a,b) R(0,3,d,a,b,0x33)
#define slt(d,a,b) R(0,2,d,a,b,0x33)
#define xor(d,a,b) R(0,4,d,a,b,0x33)
#define or(d,a,b) R(0,6,d,a,b,0x33)
#define and(d,a,b) R(0,7,d,a,b,0x33)
#define mul(d,a,b) R(1,0,d,a,b,0x33)
#define mulh(d,a,b) R(1,1,d,a,b,0x33)
#define mulhu(d,a,b) R(1,3,d,a,b,0x33)
#define divs(d,a,b) R(1,4,d,a,b,0x33)
#define rems(d,a,b) R(1,6,d,a,b,0x33)
#define divu(d,a,b) R(1,5,d,a,b,0x33)
#define remu(d,a,b) R(1,7,d,a,b,0x33)
#define addi(d,a,i) I(0,d,a,i,0x13)
#define andi(d,a,i) I(7,d,a,i,0x13)
#define xori(d,a,i) I(4,d,a,i,0x13)
#define ori(d,a,i) I(6,d,a,i,0x13)
#define seqz(d,a) I(3,d,a,1,0x13)
#define snez(d,a) R(0,3,d,x0,a,0x33)
#define slli(d,a,i) I(1,d,a,i,0x13)
#define srli(d,a,i) I(5,d,a,i,0x13)
#define srai(d,a,i) I(5,d,a,(i)|0x400,0x13)
#define lw(d,a,i) I(2,d,a,i,3)
#define sw(v,a,i) S(2,v,a,i,0x23)
#define flw(d,a,i) I(2,d,a,i,7)
#define fsw(v,a,i) S(2,v,a,i,0x27)
#define jr(a) I(0,x0,a,0,0x67)
#define FOP(f7,d,a,b) R(f7,7,d,a,b,0x53)              /* Rundung aus frm */
#define fmv(d,a) R(0x10,0,d,a,a,0x53)
#define fneg(d,a) R(0x10,1,d,a,a,0x53)
#define fabs_(d,a) R(0x10,2,d,a,a,0x53)
#define feq(d,a,b) R(0x50,2,d,a,b,0x53)
#define flt(d,a,b) R(0x50,1,d,a,b,0x53)
#define fcvt_ws(d,a) R(0x60,7,d,a,0,0x53)
#define fcvt_sw(d,a) R(0x68,7,d,a,0,0x53)
#define fmv_wx(d,a) R(0x78,0,d,a,0,0x53)
#define fmv_xw(d,a) R(0x70,0,d,a,0,0x53)
enum { BEQ = 0, BNE = 1, BLT = 4, BGE = 5, BLTU = 6, BGEU = 7 };
static void mv(int d, int a){ if (d != a) addi(d, a, 0); }
static void li(int d, u32 v){ s32 s = (s32)v; if (s >= -2048 && s < 2048) { addi(d, x0, s); return; } u32 hi = (v + 0x800) & 0xfffff000u; w(hi | (u32)d << 7 | 0x37); if (v & 0xfff) addi(d, d, (int)(v & 0xfff)); }
static u32 benc(int c,int a,int b,s32 o){ u32 u=(u32)o; return (u>>12&1)<<31|(u>>5&63)<<25|(u32)b<<20|(u32)a<<15|(u32)c<<12|(u>>1&15)<<8|(u>>11&1)<<7|0x63; }
static u32 jenc(int d,s32 o){ u32 u=(u32)o; return (u>>20&1)<<31|(u>>1&0x3ff)<<21|(u>>11&1)<<20|(u>>12&0xff)<<12|(u32)d<<7|0x6f; }
static s32 weg(const u32 *von, const u32 *nach){ return (s32)((const u8 *)nach - (const u8 *)von); }
static void jal(int d, u32 *t){ s32 o = weg(cp, t); if (o >= -0x100000 && o < 0x100000) w(jenc(d, o)); else { int r = d ? d : t0; u32 h = ((u32)o + 0x800) & 0xfffff000u; w(h | (u32)r << 7 | 0x17); I(0, d, r, (int)((u32)o & 0xfff), 0x67); } }  /* weiter als 1 MB: auipc; jalr. t0 traegt bei leicht() das Ziel und muss heil bleiben */
static u32 *bra(int c,int a,int b){ u32 *p = cp; w(benc(c, a, b, 0)); return p; }
static int zu_weit; static u32 *kopf;
/* Stellen, die angesprungen werden: Darueber hinweg ordnet ordnen() nichts um */
static u32 *marke[1024]; static int n_marke;
static void merke(void){ if (n_marke < 1024) marke[n_marke++] = cp; }
static void fix(u32 *p){ fw_leer(); merke(); u32 i = *p; if (weg(p, cp) > 4000) zu_weit = 1; *p = benc((int)(i >> 12 & 7), (int)(i >> 15 & 31), (int)(i >> 20 & 31), weg(p, cp)); }

/* --- Flags: wer liest, wer schreibt --- */
enum { FC = 1, FZ = 2, FS_ = 4, FO = 8, FP = 16, FALL = 31, FRET = FC | FZ | FS_ };
static int cuse(int c){ static const u8 u[8] = { FO, FC, FZ, FC|FZ, FS_, FP, FS_|FO, FS_|FO|FZ }; return u[c >> 1 & 7]; }
static void flg(const In *d, int *use, int *def){
    int o = d->op; *use = *def = 0;
    if (d->esc) { if ((o & 0xF0) == 0x80 || (o & 0xF0) == 0x90) *use = cuse(o); else if (o == 0xAF) *def = FALL; else if (o == 0xA4 || o == 0xAC || o == 0xA5 || o == 0xAD || o == 0xBC || o == 0xBD) *def = FALL; else if (o == 0xA3 || o == 0xAB || o == 0xB3 || o == 0xBA) *def = FC; return; }
    if (o < 0x40 && (o & 7) < 6) { *def = FALL; if ((o >> 3) == 2 || (o >> 3) == 3) *use = FC; return; }
    if (o >= 0x40 && o < 0x50) { *def = FALL & ~FC; return; }
    if (o >= 0x70 && o < 0x80) { *use = cuse(o); return; }
    switch (o) {
    case 0xE0: case 0xE1: *use = FZ; return;
    case 0x80: case 0x81: case 0x83: *def = FALL; if (d->reg == 2 || d->reg == 3) *use = FC; return;
    case 0x69: case 0x6B: case 0x84: case 0x85: case 0xA8: case 0xA9: case 0x9D: *def = FALL; return;
    case 0x9E: *def = FALL & ~FO; return; case 0x9C: *use = FALL; return; case 0x9F: *use = FALL & ~FO; return;
    case 0xC0: case 0xC1: if (!(d->imm & 31)) return;      /* um 0 schieben laesst alles stehen */ /* fallthrough */
    case 0xD0: case 0xD1: case 0xD2: case 0xD3: if (d->reg == 2 || d->reg == 3) *use = FC; *def = d->reg < 4 ? FC | FO : FALL; return;
    case 0xF5: *use = FC; *def = FC; return; case 0xF8: case 0xF9: *def = FC; return;
    case 0xF6: case 0xF7: if (d->reg != 2) *def = FALL; return;
    case 0xFE: case 0xFF: if (d->reg < 2) *def = FALL & ~FC; return;
    case 0xA6: case 0xA7: case 0xAE: case 0xAF: *def = d->rep ? 0 : FALL; return; } }
static int leben2(u32 ip, int tiefe);
static int leben(u32 ip, int tiefe){ static struct { u32 ip, l; } m[2048]; if (tiefe) return leben2(ip, tiefe); u32 h = (ip ^ ip >> 11) & 2047; if (m[h].ip != ip) { m[h].l = (u32)leben2(ip, 0); m[h].ip = ip; } return (int)m[h].l; }
static int leben2(u32 ip, int tiefe){                     /* welche Flags werden ab ip noch gelesen? */
    int l = 0, tot = 0;
    for (int i = 0; i < 20; i++) { if (ip - LO >= N_IP) return l; In d; dec(&d, ip); int u, f; flg(&d, &u, &f); l |= u & ~tot; tot |= f; if ((tot & FALL) == FALL) return l;
        if (!d.esc && (d.op == 0xC3 || d.op == 0xC2)) return l | (FRET & ~tot);                       /* handgeschriebene Routinen melden Ergebnisse in den Flags */
        if (!d.esc && d.op == 0xE8) return tiefe >= 3 ? l | (FALL & ~tot) : l | (leben(d.imm, tiefe + 1) & ~tot);
        if (!d.esc && d.op == 0xFF && d.reg >= 2 && d.reg <= 5) return l;
        if (!d.esc && (d.op == 0xE9 || d.op == 0xEB)) { ip = d.imm; continue; }
        if ((d.esc && (d.op & 0xF0) == 0x80) || (!d.esc && (d.op >> 4 == 7 || d.op == 0xE2 || d.op == 0xE3))) { if (tiefe >= 3) return l | (FALL & ~tot); l |= leben(d.imm, tiefe + 1) & ~tot; }
        ip += d.len; }
    return l | (FALL & ~tot); }

u32 jit_leben(u32 ip){ return (u32)leben(ip, 0); }
/* --- Zustand beim Uebersetzen --- */
enum { HOME, NULLF, SUBF, ADDF, REGF };
typedef struct { u8 zs, cf, of, a, b, r, z; s8 dummy; } Lz;   /* a,b,r: RV-Register; z: Breite bei SUBF */
typedef struct { Lz lz; u8 perm[8]; u8 top; } Zu;
static Zu Z; static int live, live_in, jetzt_naechster;
static struct { u8 art, g; u32 k; s32 off; u32 zeit; } pool[7]; static const u8 PR[7] = { a2, a3, a4, a5, a6, a7, ra }; static u32 uhr;
static u32 kz[8];                                       /* sicher geloeschte Bits */
static s32 cxk = -1;                                    /* ECX ist hier sicher diese kleine Konstante */
static int schief;                                     /* 0 nein, 1 unbekannt wie weit, 2 sicher um 2 Byte, 3 sicher um 1 oder 3 Byte */
static struct { u32 *b; u32 ip; Zu z; int n, art; u32 hier; } seite[2 * MAXI + 8]; static int n_seite;      /* art 1: hinaus in den Hauptlauf */
static u32 *direkt, *direkt_ab;                         /* bedingter Sprung, dessen Ausgangsstueck an direkt_ab beginnt: Ist es sonst leer, springt er gleich ans Ziel */
static int fest_zeiger(int r){ for (int i = 0; i < 7; i++) if (PR[i] == r) return pool[i].art == 2; return 0; }        /* zeigt auf Programmdaten, nie in den Stapel */
static void pool_leer(void){ fw_leer(); for (int i = 0; i < 7; i++) pool[i].art = 0; }
static int pool_neu(void){ int m = -1; for (int i = 0; i < 7; i++) { if (pool[i].art == 3) continue; if (!pool[i].art) { m = i; break; } if (m < 0 || pool[i].zeit < pool[m].zeit) m = i; }      /* reservierte (art 3) nie nehmen; zwei andere gibt es immer, siehe q_frei */
    pool[m].zeit = ++uhr; return m; }
/* Wert aus dem Hilfsregister von (t1, t2) wird nur noch in nach gebraucht: Der Befehl, der ihn eben erzeugt hat, schreibt gleich dorthin */
static void bringe(int nach, int von){
    if (nach == von) return; if (von != t1 && von != t2) { mv(nach, von); return; }
    u32 *ab = kopf; for (int i = n_marke - 1; i >= 0 && i >= n_marke - 4; i--) if (marke[i] > ab) ab = marke[i];
    for (u32 *q = cp - 1; q >= ab && q > cp - 5; q--) { u32 i = *q; int op = (int)(i & 127), rd = (int)(i >> 7 & 31), a = (int)(i >> 15 & 31), b = (int)(i >> 20 & 31), hat2 = op == 0x33 || op == 0x23;
        if (op != 0x13 && op != 0x33 && op != 0x03 && op != 0x23) break; if (op == 0x23) rd = 0;
        if (rd == von) { *q = (i & ~0xF80u) | (u32)nach << 7; if (nach >= RX(0) && nach <= RX(7)) for (int k = 0; k < N_FW; k++) if (fw[k].reg == nach) fw[k].da = 0; return; }
        if (rd == nach || a == von || a == nach || (hat2 && (b == von || b == nach))) break; }
    mv(nach, von); }
static void vor_schreiben(int g, s32 delta, int nur_delta){    /* Gastregister g aendert sich */
    int r = RX(g);
    if (Z.lz.zs == REGF || Z.lz.cf == ADDF) if (Z.lz.r == r) { if (live) mv(s10, r); Z.lz.r = s10; }
    if (Z.lz.zs == SUBF || Z.lz.cf == SUBF || Z.lz.of == SUBF || Z.lz.cf == ADDF) { if (Z.lz.a == r) { if (live) mv(s10, r); Z.lz.a = s10; } if (Z.lz.b == r) { if (live) mv(s11, r); Z.lz.b = s11; } }
    for (int i = 0; i < 7; i++) if (pool[i].art == 1 && pool[i].g == g) { if (nur_delta) pool[i].off += delta; else pool[i].art = 0; }
    kz[g] = 0; if (g == CX) cxk = -1; }
static int zeiger(int g, s32 *off){                      /* Zeiger auf [g]; *off kommt zum Versatz dazu */
    if (g == SP) { *off = 0; return ZSP; }
    for (int i = 0; i < 7; i++) if (pool[i].art == 1 && pool[i].g == g) { if (pool[i].off < -1800 || pool[i].off > 1800) { pool[i].art = 0; break; } pool[i].zeit = ++uhr; *off = pool[i].off; return PR[i]; }      /* zu weit gewandert: neu bilden */
    int i = pool_neu(); pool[i].art = 1; pool[i].g = (u8)g; pool[i].off = 0; add(PR[i], RX(g), s1); *off = 0; return PR[i]; }
static int seite_k(u32 h, int *im){                      /* fester Hostzeiger */
    for (int i = 0; i < 7; i++) if (pool[i].art == 2) { s32 o = (s32)(h - pool[i].k); if (o >= -2048 && o < 2040) { pool[i].zeit = ++uhr; *im = o; return PR[i]; } }
    int i = pool_neu(); u32 k = (h + 0x800) & 0xfffff000u; w(k | (u32)PR[i] << 7 | 0x37); if ((s32)(h - k) >= 2040) { addi(PR[i], PR[i], 16); k += 16; } pool[i].art = 2; pool[i].k = k; *im = (s32)(h - k); return PR[i]; }
static int gwert(int g, int t){ if (g != SP) return RX(g); sub(t, ZSP, s1); return t; }
/* effektive Adresse als Hostzeiger: Rueckgabe Basisregister, *im 12-Bit-Versatz (Platz fuer +4); benutzt t0 */
static int ea_(const In *d, int *im){
    u32 G = (u32)gm; s32 off;
    if (d->base < 0 && d->idx < 0) return seite_k(G + (u32)d->disp, im);
    int b = d->base, x = d->idx; if (b < 0 && !d->sc) { b = x; x = -1; }
    int weit = d->disp < -1800 || d->disp > 1800;
    if (weit && (u32)d->disp - 0x100000 < 0x3000000u) {   /* Feld an fester Adresse */
        int p = seite_k(G + (u32)d->disp, im);
        if (x >= 0 && d->sc) { slli(t0, RX(x), d->sc); add(t0, t0, p); if (b >= 0) add(t0, t0, gwert(b, t1)); }
        else { add(t0, p, gwert(b, t1)); if (x >= 0) add(t0, t0, RX(x)); }
        return t0; }
    int p;
    if (b >= 0) p = zeiger(b, &off); else { p = s1; off = 0; }
    s32 v = d->disp + off;
    if (x >= 0) { if (d->sc) { slli(t0, RX(x), d->sc); add(t0, t0, p); } else add(t0, p, RX(x)); p = t0; }
    if (v < -2048 || v > 2040) { u32 hi = ((u32)v + 0x800) & 0xfffff000u; w(hi | (u32)t1 << 7 | 0x37); add(t0, t1, p); p = t0; v = (s32)((u32)v - hi); if (v > 2040) { addi(t0, t0, 16); v -= 16; } }
    *im = v; return p; }
static int ea(const In *d, int *im){
    int p = ea_(d, im); if (d->seg != 1 && d->seg < 5) return p;
    lw(t1, s0, OFS(sb) + 4 * (d->seg - 1)); add(t0, p, t1); return t0; }
static void eawert(const In *d, int r){                  /* LEA */
    s32 v = d->disp; int b = d->base, x = d->idx, c = 0;
    if (x >= 0) { if (d->sc) { slli(t0, RX(x), d->sc); c = t0; } else c = RX(x); }
    if (b >= 0) { int q = gwert(b, t1); if (c) { add(t0, c, q); c = t0; } else c = q; }
    if (!c) { li(r, (u32)v); return; }
    if (v >= -2048 && v < 2048) addi(r, c, v); else { li(t2, (u32)v); add(r, c, t2); } }
/* Speicherzugriffe; sg = vorzeichenrichtig */
static int hilf(int p){ int m = -1; for (int i = 0; i < 7; i++) if (PR[i] != p && pool[i].art != 3 && (m < 0 || !pool[i].art || (pool[m].art && pool[i].zeit < pool[m].zeit))) m = i; pool[m].art = 3; return m; }       /* zwei freie Register aus dem Zeigerspeicher */
/* Adresse aus t0 in ein Zeigerregister umziehen; es haelt bis zum naechsten pool_neu */
static int retten(int p){ int i = hilf(-1); pool[i].art = 0; mv(PR[i], p); return PR[i]; }
static void lade(int r, int p, int im, int z, int sg){
    if (schief && z > 1) { int i = hilf(p), j = hilf(p), x = PR[i], y = PR[j]; pool[i].art = pool[j].art = 0;
        if (z == 2) { I(sg ? 0 : 4, x, p, im + 1, 3); I(4, r, p, im, 3); slli(x, x, 8); or(r, r, x); return; }
        if (schief == 2) { I(5, x, p, im + 2, 3); I(5, r, p, im, 3); slli(x, x, 16); or(r, r, x); return; }
        if (schief == 3) { I(4, x, p, im + 3, 3); I(5, y, p, im + 1, 3); I(4, r, p, im, 3); slli(x, x, 24); slli(y, y, 8); or(x, x, y); or(r, r, x); return; }
        I(4, x, p, im + 3, 3); I(4, y, p, im + 2, 3); slli(x, x, 8); or(x, x, y); I(4, y, p, im + 1, 3); slli(x, x, 8); I(4, r, p, im, 3); or(x, x, y); slli(x, x, 8); or(r, r, x); return; }
    I(z == 4 ? 2 : z == 2 ? (sg ? 1 : 5) : (sg ? 0 : 4), r, p, im, 3); }
static void ablage(int v, int p, int im, int z){
    if (schief && z > 1) { int i = hilf(p), x = PR[i]; pool[i].art = 0; if (z == 4 && schief == 2) { S(1, v, p, im, 0x23); srli(x, v, 16); S(1, x, p, im + 2, 0x23); return; }
        S(0, v, p, im, 0x23); srli(x, v, 8); if (z == 2) { S(0, x, p, im + 1, 0x23); return; } if (schief == 3) S(1, x, p, im + 1, 0x23); else { S(0, x, p, im + 1, 0x23); srli(x, v, 16); S(0, x, p, im + 2, 0x23); }
        srli(x, v, 24); S(0, x, p, im + 3, 0x23); return; }
    S(z == 4 ? 2 : z == 2 ? 1 : 0, v, p, im, 0x23); }
static void sext(int d, int a, int z){ if (z == 4) mv(d, a); else { slli(d, a, 32 - 8 * z); srai(d, d, 32 - 8 * z); } }
/* Register lesen: sg 0 = nullerweitert, 1 = vorzeichenrichtig, 2 = obere Bits egal */
static int lies(int i, int z, int sg, int t){
    if (z == 4) return gwert(i, t);
    if (z == 2) { int r = gwert(i, t); if (sg == 2 || (!sg && !(~kz[i] & 0xFFFF0000u) && i != SP)) return r; slli(t, r, 16); if (sg) srai(t, t, 16); else srli(t, t, 16); return t; }
    if (i < 4) { int r = RX(i); if (sg == 2) return r; if (!sg) { if (!(~kz[i] & 0xFFFFFF00u)) return r; andi(t, r, 255); return t; } slli(t, r, 24); srai(t, t, 24); return t; }
    int r = RX(i - 4); if (sg == 1) { slli(t, r, 16); srai(t, t, 24); return t; }
    srli(t, r, 8); if (sg == 2 || !(~kz[i - 4] & 0xFFFF0000u)) return t; andi(t, t, 255); return t; }
/* Welche Teile der Gastregister nach dem laufenden Befehl noch gelesen werden: 1 = Bits 0-7, 2 = 8-15, 4 = 16-31 (siehe teile()) */
static u8 lebt[8]; static u32 fehler_strecke;
static int op2(const In *d){ return d->op == 0xB7 || d->op == 0xBF; }
/* Register schreiben: v enthaelt den Wert, null = v ist schon nullerweitert; zerstoert a1 */
static void schreib(int i, int v, int z, int null){
    if (z == 4) { vor_schreiben(i, 0, 0); if (i == SP) add(ZSP, v, s1); else bringe(RX(i), v); return; }
    int g = z == 1 && i >= 4 ? i - 4 : i, r = RX(g); u32 k = kz[g];
    if (g != SP && !(lebt[g] & 4)) {                    /* obere Haelfte ist egal */
        if (z == 2) { vor_schreiben(g, 0, 0); mv(r, v); kz[g] = null ? 0xFFFF0000u : 0; return; }
        if (i < 4 && !(lebt[g] & 2)) { vor_schreiben(g, 0, 0); mv(r, v); kz[g] = null ? 0xFFFFFF00u : 0; return; }
        if (i >= 4) { if (!(lebt[g] & 1)) { vor_schreiben(g, 0, 0); slli(r, v, 8); kz[g] = null ? 0xFFFF00FFu : 0xFFu; return; }
            slli(a1, v, 8); vor_schreiben(g, 0, 0); if (~k & 0xFFFFFF00u) andi(r, r, 255); or(r, r, a1); kz[g] = null ? 0xFFFF0000u : 0; return; } }
    if (z == 2) { int q = v; if (!null) { slli(a1, v, 16); srli(a1, a1, 16); q = a1; } if (!(~k & 0xFFFF0000u)) { vor_schreiben(g, 0, 0); mv(r, q); kz[g] = 0xFFFF0000u; return; } vor_schreiben(g, 0, 0); srli(r, r, 16); slli(r, r, 16); or(r, r, q); return; }
    if (i < 4) { int q = v; if (!null) { andi(a1, v, 255); q = a1; } if (!(~k & 0xFFFFFF00u)) { vor_schreiben(g, 0, 0); mv(r, q); kz[g] = k; return; } vor_schreiben(g, 0, 0); andi(r, r, -256); or(r, r, q); kz[g] = k & 0xFFFFFF00u; return; }
    { int q = v, kurz = !!(~k & 0xFFFF0000u) && r != v && v != t0; if (!kurz) { if (!null) { andi(a1, v, 255); q = a1; } slli(a1, q, 8); } u32 kk = k; vor_schreiben(g, 0, 0); if (!(~kk & 0xFFFF0000u)) { andi(r, r, 255); or(r, r, a1); kz[g] = 0xFFFF0000u; } else if (kurz) { srli(t0, r, 8); xor(t0, t0, q); andi(t0, t0, 255); slli(t0, t0, 8); xor(r, r, t0); kz[g] = kk & 0xFFFF0000u; } else { w(0xFFFF0000u | (u32)t0 << 7 | 0x37); addi(t0, t0, 255); and(r, r, t0); or(r, r, a1); kz[g] = kk & 0xFFFF0000u; } } }

/* --- Flags auswerten --- */
static void f_res(int t){ Lz *l = &Z.lz; if (l->zs == HOME) mv(t, t5); else if (l->zs == REGF) mv(t, l->r); else { sub(t, l->a, l->b); if (l->z < 4) sext(t, t, l->z); } }
static void f_cf(int t){ Lz *l = &Z.lz; switch (l->cf) { case HOME: mv(t, t3); break; case NULLF: mv(t, x0); break; case SUBF: sltu(t, l->a, l->b); break; case ADDF: sltu(t, l->r, l->a); break; } }
static void f_of(int t){ Lz *l = &Z.lz; switch (l->of) { case HOME: mv(t, t4); break; case NULLF: mv(t, x0); break; case SUBF: sub(t, l->a, l->b); if (l->z < 4) sext(t, t, l->z); slt(a1, l->a, l->b); srli(t, t, 31); xor(t, t, a1); break; } }
static void daheim(int f){                              /* gebrauchte Flags in ihre Heimatregister bringen */
    Lz *l = &Z.lz; if ((f & FO) && l->of != HOME) f_of(t4); if ((f & FC) && l->cf != HOME) f_cf(t3); if ((f & (FZ | FS_ | FP)) && l->zs != HOME) f_res(t5); }
static void alle_daheim(int f){ daheim(f); Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; }
/* Bedingung c als RV-Vergleich: springt, wenn sie gilt; benutzt t0,t1,a1 */
static void beding(int c, int *op, int *a, int *b){
    Lz *l = &Z.lz; int o = BNE; *b = x0;
    switch (c >> 1) {
    case 0: f_of(t0); *a = t0; break;
    case 1: if (l->cf == SUBF) { o = BLTU; *a = l->a; *b = l->b; } else if (l->cf == HOME) *a = t3; else { f_cf(t0); *a = t0; } break;
    case 2: if (l->zs == SUBF) { o = BEQ; *a = l->a; *b = l->b; } else { o = BEQ; *a = l->zs == HOME ? t5 : l->r; } break;
    case 3: if (l->cf == SUBF && l->zs == SUBF) { o = BGEU; *a = l->b; *b = l->a; } else if (l->cf == NULLF && l->zs != SUBF) { o = BEQ; *a = l->zs == HOME ? t5 : l->r; } else { f_res(t0); seqz(t0, t0); f_cf(t1); or(t0, t0, t1); *a = t0; } break;
    case 4: if (l->zs == SUBF) { f_res(t0); *a = t0; } else *a = l->zs == HOME ? t5 : l->r; o = BLT; break;
    case 5: f_res(t0); srli(t1, t0, 4); xor(t0, t0, t1); andi(t0, t0, 15); li(t1, 0x9669); srl(t0, t1, t0); andi(t0, t0, 1); *a = t0; break;
    case 6: if (l->zs == SUBF && l->of == SUBF) { o = BLT; *a = l->a; *b = l->b; } else if (l->of == NULLF && l->zs != SUBF) { o = BLT; *a = l->zs == HOME ? t5 : l->r; } else { f_of(t1); f_res(t0); srli(t0, t0, 31); xor(t0, t0, t1); *a = t0; } break;
    default: if (l->zs == SUBF && l->of == SUBF) { o = BGE; *a = l->b; *b = l->a; } else if (l->of == NULLF && l->zs != SUBF) { o = BGE; *b = l->zs == HOME ? t5 : l->r; *a = x0; } else { f_of(t1); f_res(t0); srli(a1, t0, 31); xor(t1, t1, a1); seqz(t0, t0); or(t0, t0, t1); *a = t0; } }
    *op = c & 1 ? o ^ 1 : o; }
/* Ergebnis eines Befehls, der die Flags neu setzt: Die alten zu retten waere nicht nur unnoetig, es ueberschriebe das neue Ergebnis in s10 */
static void schreib_neu(int i, int v, int z, int null){ int l = live; live = 0; schreib(i, v, z, null); live = l; }
static void setz_res(int r){ Z.lz.zs = REGF; Z.lz.r = (u8)r; Z.lz.cf = Z.lz.of = NULLF; }
static int halte_frei(int r){ return r == x0 || r == s10 || r == s11 || (r >= s2 && r <= s9 && r != ZSP) || jetzt_naechster; }
static int halte(int r, int h){                         /* Zwischenwert fuer spaetere Flags aufheben */
    if (r == x0 || r == s10 || r == s11 || (r >= s2 && r <= s9 && r != ZSP) || jetzt_naechster) return r; mv(h, r); return h; }
static int halte_neu(int r, int h){ int q = halte_frei(r); if (q) return r; bringe(h, r); return h; }

/* --- Blockausgaenge --- */
static int n_tab8;
static u32 nachschlag(u32 ip, int top){ if (ip - LO >= N_IP) return 0; if (!top) return tbl[ip - LO]; u32 h = (ip * 31 + (u32)top) % N8; while (tab8[h].c) { if (tab8[h].ip == ip && tab8[h].top == (u32)top) return tab8[h].c; h = (h + 1) % N8; } return 0; }
static void eintrag(u32 ip, int top, u32 c){ if (nachschlag(ip, top)) return; if (!top) { tbl[ip - LO] = c; return; } u32 h = (ip * 31 + (u32)top) % N8; while (tab8[h].c) h = (h + 1) % N8; tab8[h].ip = ip; tab8[h].top = (u32)top; tab8[h].c = c; n_tab8++; }
static void fpu_ordnen(void){                           /* fxch-Vertauschungen aufloesen */
    for (int i = 0; i < 8; i++) while (Z.perm[i] != i) { int j = Z.perm[i], k = Z.perm[j]; /* Platz i steckt in Register j */
        fmv(ft0, FPR[i]); fmv(FPR[i], FPR[j]); fmv(FPR[j], ft0); Z.perm[i] = (u8)i; for (int q = 0; q < 8; q++) if (q != i && Z.perm[q] == i) { Z.perm[q] = (u8)j; break; } (void)k; } }
static void zaehl(int n){
#ifdef JIT_PRUEF
    lui_zahl: li(t0, (u32)&blk_zahl); li(t1, (u32)n); sw(t1, t0, 0); goto e; e: if (0) goto lui_zahl;
#else
    (void)n;
#endif
}
/* fence.i leert auf dem Geraet den ganzen Befehls- und Datencache (der Simulator rechnet dafuer keine Zeit). Deshalb werden
 * fest bekannte Folgebloecke gleich mit uebersetzt und der Cache je Stapel nur einmal geleert. */
#ifndef JIT_STAPEL
#define JIT_STAPEL 8
#endif
static Zu leer; static struct { u32 ip, top; } folgt[64]; static int n_folgt, folgt_da;
/* Was noch fehlt, aber fest erreichbar ist: Ziele direkter Spruenge und Rufe aus schon Uebersetztem, dazu jede Stelle, auf die das Programm einen Zeiger ins
 * Codesegment haelt (Relokationstabelle). jit_voraus() uebersetzt das auf Vorrat, waehrend ohnehin gewartet wird, damit es nicht mitten in einem Bild geschehen
 * muss. Es geht dabei der Adresse nach reihum durchs Programm: So liegt beieinander, was zusammengehoert. In der Reihenfolge der Entdeckung uebersetzt traefe der
 * Befehlscache seltener, das Rennen rechnete 2 % laenger */
static u32 b_spaet[N_IP / 32 + 1], sp_ip, sp_n; static int zeiger_da;
static void spaeter(u32 ip){ ip -= LO; if (ip < N_IP && !(b_spaet[ip / 32] >> (ip & 31) & 1)) { b_spaet[ip / 32] |= 1u << (ip & 31); sp_n++; } }
static void vormerken(u32 ip, u32 top){ if (!top) spaeter(ip); if (n_folgt < 64 && ip - LO < N_IP && !nachschlag(ip, (int)top)) { folgt[n_folgt].ip = ip; folgt[n_folgt++].top = top; } }
static int nah_genug(const u32 *b, const u32 *c){ s32 o = weg(b, c); return o >= -4000 && o < 4000; }
static void umbiegen(u32 *b, const u32 *c){ u32 i = *b; *b = benc((int)(i >> 12 & 7), (int)(i >> 15 & 31), (int)(i >> 20 & 31), weg(b, c)); }
/* Sprung auf Block (ip, Z.top) in genau einem Wort; link: ra oder x0. Weit entfernte und unbekannte Ziele gehen ueber den kalten Bereich */
static void weit_stueck(u32 *k, u32 c){ s32 o = weg(k, (u32 *)c); u32 h = ((u32)o + 0x800) & 0xfffff000u; k[0] = h | (u32)t1 << 7 | 0x17; k[1] = ((u32)o & 0xfff) << 20 | (u32)t1 << 15 | 0x67; }
static void sprung(u32 ip, int link){
    u32 *k = kalt, *hier = cp; int top = Z.top;
#ifndef JIT_PRUEF
    u32 c = nachschlag(ip, top);
    int leeres = direkt && cp == direkt_ab;
    if (c && leeres && nah_genug(direkt, (u32 *)c)) { umbiegen(direkt, (u32 *)c); return; }
    if (c) { s32 o = weg(cp, (u32 *)c); if (o >= -0x100000 && o < 0x100000) { w(jenc(link, o)); return; } weit_stueck(k, c); kalt += 2; w(jenc(link, weg(hier, k))); return; }
    { vormerken(ip, (u32)top);
        s32 i = off_frei; if (i >= 0) off_frei = offen[i].naechst; else if (n_offen < N_OFF) i = n_offen++; if (i >= 0) { if (n_neu < 1025) { if (n_neu < 1024) neu_off[n_neu] = i; n_neu++; } offen_b[i] = leeres ? direkt : 0; offen[i].w = cp; offen[i].ip = ip; offen[i].top = (u32)top; offen[i].naechst = off_kopf[OFFH(ip)] - 1; off_kopf[OFFH(ip)] = i + 1; } }
#endif
    w(jenc(link, weg(hier, k))); hier = cp; cp = k; li(t2, ip); li(t1, (u32)top); jal(x0, st_out); kalt = cp; cp = hier; }
static void raus(u32 ip){ spaeter(ip); li(t2, ip); li(t1, Z.top); jal(x0, st_out); }
static u32 hier_ip;                                     /* Anfang des laufenden Blocks: Spruenge dorthin oder davor sind Schleifen */
/* Schleifen zaehlen t6 herunter; geprueft wird am Anfang jedes Blocks, der Ziel eines Rueckwaertssprungs ist (b_kopf), sonst hier */
/* b_nah: Nur eine Bytefolge, die wie ein kurzer Sprung aussieht, zeigt hierher. Beim ersten Fragen wird nachgesehen, ob dort wirklich ein Befehl beginnt; die
 * Antwort bleibt danach gleich. Eine falsche Absage waere nur langsam: Der Ruecksprung fragt dann selbst ab */
static int kopf_da(u32 ip){
    if (ip - LO >= N_IP) return 0; if (BIT(b_kopf, ip)) return 1; if (!BIT(b_nah, ip)) return 0; u8 bit = (u8)(1u << ((ip - LO) & 7)); b_nah[(ip - LO) >> 3] &= (u8)~bit;
    for (u32 a = ip; a < ip + 128 && a - LO < N_IP - 16; ) { In d; dec(&d, a); if (!d.esc && d.imm == ip && (d.op >> 4 == 7 || d.op == 0xEB || d.op == 0xE2 || d.op == 0xE3)) { b_kopf[(ip - LO) >> 3] |= bit; return 1; } a += d.len ? d.len : 1; }
    return 0; }
static void schleife(u32 ip, u32 ende){ if (ip > ende) return; addi(t6, t6, -1); if (kopf_da(ip)) return; u32 *p = bra(BGE, t6, x0); raus(ip); fix(p); }
/* bedingter Seitenausgang; zurueck zaehlt schon vor dem Sprung, damit das Ausgangsstueck leer bleiben kann */
static void seitwaerts(int o, int a, int b, u32 ip, int n){ if (ip <= hier_ip && kopf_da(ip)) { addi(t6, t6, -1); seite[n_seite].art = 2; } else seite[n_seite].art = 0;
    seite[n_seite].b = bra(o, a, b); seite[n_seite].hier = hier_ip; seite[n_seite].ip = ip; seite[n_seite].z = Z; seite[n_seite++].n = n; }
#ifdef GIFT
static void vergifte(u32 ip);
#else
#define vergifte(ip) (void)0
#endif
static void ausgang(u32 ip, int n, int gezaehlt){ daheim(leben(ip, 0)); fpu_ordnen(); vergifte(ip); zaehl(n); if (!gezaehlt) schleife(ip, hier_ip); sprung(ip, x0); }
/* Kette: Ist der Block, mit dem es weitergeht, noch nicht uebersetzt, kommt er gleich dahinter; das spart den Sprung */
#ifndef KETTE
#define KETTE 12
#endif
static u32 kette[KETTE + 1], naechst; static int n_kette, kette_an = 1;
static int voll_kette(void);
static void weiter(u32 ip){
#ifndef JIT_PRUEF
    if (kette_an && n_kette < KETTE && !Z.top && ip - LO < N_IP && !nachschlag(ip, 0) && !voll_kette()) { naechst = ip; return; }
#endif
    sprung(ip, x0); }
static void ausgang_ende(u32 ip, int n){ daheim(leben(ip, 0)); fpu_ordnen(); vergifte(ip); zaehl(n); schleife(ip, hier_ip); weiter(ip); }
/* Aufruf und Ruecksprung als Paar, damit die CPU das Ziel vorhersagt: Der Aufruf legt neben der x86-Ruecksprungadresse die eigene ab
 * (rk, nach Stapelplatz), dahinter prueft ein kurzes Stueck, ob es die richtige war. t2 = x86-Ruecksprungadresse */
#define RK_WEG 12
static void rk_ablegen(void){ andi(t0, ZSP, 0x3FC); add(t0, t0, s0); w((u32)a0 << 7 | 0x17); sw(a0, t0, OFS(rk)); }      /* danach muss genau ein Wort bis zur Rueckkehr folgen */
static u32 *st_disp_nah(void){ s32 o = weg(cp, st_disp); if (o >= -0x100000 && o < 0x100000) return st_disp; u32 *k = kalt; weit_stueck(k, (u32)st_disp); kalt += 2; return k; }
static void rk_rueckkehr(u32 nip);
static void ausgang_t2(int n){ fpu_ordnen(); zaehl(n);   /* Ziel in t2 */
#ifdef JIT_PRUEF
    li(t1, Z.top); jal(x0, st_out);
#else
    if (Z.top) { li(t1, Z.top); jal(x0, st_disp8); } else jal(x0, st_disp);
#endif
}
static void ruf_c(u32 ip, void *f){                     /* C-Funktion mit vollem Zustand aufrufen */
    alle_daheim(live_in | live); fpu_ordnen(); li(t2, ip); li(t1, Z.top); li(a0, (u32)f); jal(ra, st_ruf); pool_leer(); cxk = -1; for (int i = 0; i < 8; i++) kz[i] = 0; }
#ifdef STAT
u32 stat_ip[4096], stat_n[4096];
static void c_schritt(void){ jit_schritte++; u32 h = cpu.ip % 4096; while (stat_ip[h] && stat_ip[h] != cpu.ip) h = (h + 1) % 4096; stat_ip[h] = cpu.ip; stat_n[h]++; cpu_step(); }
#else
static void c_schritt(void){ jit_schritte++; cpu_step(); }
#endif

/* leichter Aufruf: Gastregister und x87-Plaetze sind beim C-Aufruf ohnehin gesichert; a0..a2 Argumente, Ergebnis a0,a1; Adresse in t1 (t0 und ra gelten der CPU als Ruecksprungregister) */
static void leicht(void *f){ li(t1, (u32)f); jal(ra, st_leicht); pool_leer(); }
/* Kopie mit verschiedener Ausrichtung: Ziel ausrichten, Quellworte zusammenschieben (nur wenn sich die Bereiche nicht auf 8 Byte naehern) */
static u32 h_versetzt(u8 *a, const u8 *b, u32 n){ u32 n0 = n; while ((u32)a & 3) *a++ = *b++, n--; u32 k = ((u32)b & 3) * 8, k2 = 32 - k; const u32 *q = (const u32 *)((u32)b & ~3u); u32 v = *q++, *z = (u32 *)a;
    for (; n >= 20; n -= 16, z += 4, q += 4) { u32 c = q[0], d = q[1], e = q[2], f = q[3]; z[0] = v >> k | c << k2; z[1] = c >> k | d << k2; z[2] = d >> k | e << k2; z[3] = e >> k | f << k2; v = f; }
    for (; n >= 8; n -= 4) { u32 c = *q++; *z++ = v >> k | c << k2; v = c; } return n0 - n; }
static void h_movsd(u32 *z, const u32 *q, u32 n){ u32 ab = (u32)z - (u32)q; if (ab < 4) { if (ab) { u8 *a = (u8 *)z; const u8 *b = (const u8 *)q; for (; n; n--, a += 4, b += 4) { u32 v; memcpy(&v, b, 4); memcpy(a, &v, 4); } } return; }
    if (((u32)z | (u32)q) & 3) { u8 *a = (u8 *)z; const u8 *b = (const u8 *)q; n *= 4; if (ab & 3 || n < 16) { if (n >= 24 && ab >= 32 && ab & 3) { u32 m = h_versetzt(a, b, n); a += m; b += m; n -= m; } for (; n; n--) *a++ = *b++; return; } while ((u32)a & 3) *a++ = *b++, n--; for (; n >= 4; n -= 4, a += 4, b += 4) *(u32 *)a = *(const u32 *)b; for (; n; n--) *a++ = *b++; return; }
    if (ab >= 32) for (; n >= 8; n -= 8, z += 8, q += 8) { u32 a = q[0], b = q[1], c = q[2], d = q[3], e = q[4], f = q[5], g = q[6], h = q[7]; z[0] = a; z[1] = b; z[2] = c; z[3] = d; z[4] = e; z[5] = f; z[6] = g; z[7] = h; }
    if (ab >= 16) for (; n >= 4; n -= 4, z += 4, q += 4) { u32 a = q[0], b = q[1], c = q[2], d = q[3]; z[0] = a; z[1] = b; z[2] = c; z[3] = d; } for (; n; n--) *z++ = *q++; }
static void h_movsb(u8 *z, const u8 *q, u32 n){ u32 ab = (u32)z - (u32)q; if (n >= 16 && !(ab & 3) && ab >= 4) { while ((u32)z & 3) *z++ = *q++, n--; h_movsd((u32 *)z, (const u32 *)q, n >> 2); z += n & ~3u; q += n & ~3u; n &= 3; } else if (n >= 24 && ab & 3 && ab >= 32) { u32 m = h_versetzt(z, q, n); z += m; q += m; n -= m; } for (; n; n--) *z++ = *q++; }
/* Kopierleiter: n-mal je 4 Byte in zwei Zeilen mit Abstand t, in der Reihenfolge der x86-Befehle, falls sich die Bereiche beruehren */
/* Eine Zeile, l durch 4 teilbar: ganze Zielworte aus verschobenen Quellworten; die Randworte werden mit dem gemischt, was schon dasteht */
static inline void zeile(u8 *z, const u8 *q, u32 l){
    u32 r = (u32)z & 3, v = (((u32)q - r) & 3) * 8, x, *d = (u32 *)((u32)z - r), *e = d + (r + l) / 4; const u32 *s = (const u32 *)(((u32)q - r) & ~3u); u32 m = ~0u << 8 * r;
    if (!v) { x = *s++; x = (x & m) | (*d & ~m); *d++ = x; for (; e - d >= 2; d += 2, s += 2) { u32 a = s[0], b = s[1]; d[0] = a; d[1] = b; } if (d != e) *d++ = *s++; if (r) *d = (*s & ~m) | (*d & m); return; }
    u32 w4 = 32 - v, a = s[0], b = s[1]; s += 2; x = a >> v | b << w4; x = (x & m) | (*d & ~m); *d++ = x;
    for (; e - d >= 2; d += 2, s += 2) { u32 c = s[0]; x = b >> v | c << w4; d[0] = x; b = s[1]; x = c >> v | b << w4; d[1] = x; }
    if (d != e) { a = *s++; *d++ = b >> v | a << w4; b = a; } if (r) { x = b >> v; if (8 * r > w4) x |= *s << w4; *d = (x & ~m) | (*d & m); } }
static void h_leiter(u8 *z, const u8 *q, u32 t, u32 n){ u32 l = 4 * n, a = (u32)(z - q);
    if ((u32)(t + l) < 2 * l || (u32)(a - t + l) < 2 * l || (u32)(a + t + l) < 2 * l || a - 1 < 7) { for (; n; n--, z += 4, q += 4) { u32 x, y; memcpy(&x, q, 4); memcpy(&y, q + t, 4); memcpy(z, &x, 4); memcpy(z + t, &y, 4); } return; }
    zeile(z, q, l); zeile(z + t, q + t, l); }
static void h_stosb(u8 *z, u32 v, u32 n){ v &= 255; if (n >= 16) { while ((u32)z & 3) *z++ = (u8)v, n--; u32 w4 = v * 0x01010101u; for (; n >= 4; n -= 4, z += 4) *(u32 *)z = w4; } for (; n; n--) *z++ = (u8)v; }
static void h_stosd(u8 *z, u32 v, u32 n){ if ((u32)z & 3) { for (; n; n--, z += 4) memcpy(z, &v, 4); return; }
    u32 *p = (u32 *)(void *)z; for (; n >= 32; n -= 32, p += 32) { p[0] = v; p[1] = v; p[2] = v; p[3] = v; p[4] = v; p[5] = v; p[6] = v; p[7] = v; p[8] = v; p[9] = v; p[10] = v; p[11] = v; p[12] = v; p[13] = v; p[14] = v; p[15] = v; p[16] = v; p[17] = v; p[18] = v; p[19] = v; p[20] = v; p[21] = v; p[22] = v; p[23] = v; p[24] = v; p[25] = v; p[26] = v; p[27] = v; p[28] = v; p[29] = v; p[30] = v; p[31] = v; }
    for (; n >= 16; n -= 16, p += 16) { p[0] = v; p[1] = v; p[2] = v; p[3] = v; p[4] = v; p[5] = v; p[6] = v; p[7] = v; p[8] = v; p[9] = v; p[10] = v; p[11] = v; p[12] = v; p[13] = v; p[14] = v; p[15] = v; } for (; n; n--) *p++ = v; }
static u32 h_scasb(const u8 *p, u32 v, u32 n){ v &= 255; while (n) { n--; if (*p++ == v) break; } return n; }
/* fuehrende Nullen ueber den Exponenten der Gleitkommazahl (abgerundet) */
static inline int fuehrend0(u32 v){ u32 f; __asm__("fcvt.s.wu ft0, %1, rtz\n\tfmv.x.w %0, ft0" : "=r"(f) : "r"(v) : "ft0"); return 158 - (int)(f >> 23); }
#define EIGEN(q) __asm__("" : "+r"(q))               /* sonst macht der Compiler aus Mal und Minus eine zweite Division */
/* 64/32 nach Knuth mit 16-Bit-Ziffern; h < b, Ergebnis Rest << 32 | Quotient */
static inline u64 geteilt(u32 h, u32 l, u32 b){ if (!h) { u32 q = l / b; EIGEN(q); return (u64)(l - q * b) << 32 | q; }
    if (b < 65536) { u32 v = h << 16 | l >> 16, q = v / b; EIGEN(q); u32 w4 = (v - q * b) << 16 | (l & 65535), m = w4 / b; EIGEN(m); return (u64)(w4 - m * b) << 32 | (q << 16 | m); }
    int k = fuehrend0(b); u32 d = b << k, n1 = k ? h << k | l >> (32 - k) : h, n0 = l << k, d1 = d >> 16, d0 = d & 65535;
    u32 q1 = n1 / d1; EIGEN(q1); u32 r1 = n1 - q1 * d1, m; while (q1 >= 65536 || q1 * d0 > (r1 << 16 | n0 >> 16)) { q1--; r1 += d1; if (r1 >= 65536) break; }
    u32 n = (n1 << 16 | n0 >> 16) - q1 * d; m = n / d1; EIGEN(m); r1 = n - m * d1; while (m >= 65536 || m * d0 > (r1 << 16 | (n0 & 65535))) { m--; r1 += d1; if (r1 >= 65536) break; }
    return (u64)(((n << 16 | (n0 & 65535)) - m * d) >> k) << 32 | (q1 << 16 | m); }
u64 h_div(u32 lo, u32 hi, u32 b){ if (hi < b) return geteilt(hi, lo, b); u64 v = (u64)hi << 32 | lo; return b ? (u64)(u32)(v % b) << 32 | (u32)(v / b) : 0; }      /* hi >= b: auf dem PC eine Ausnahme */
u64 h_idiv(u32 lo, u32 hi, s32 b){ s64 v = (s64)((u64)hi << 32 | lo); u32 ub = b < 0 ? -(u32)b : (u32)b; u64 uv = v < 0 ? -(u64)v : (u64)v; u32 h = (u32)(uv >> 32);
    if (h >= ub) return (u64)(u32)(v % b) << 32 | (u32)(v / b);           /* Ueberlauf: auf dem PC eine Ausnahme */
    uv = geteilt(h, (u32)uv, ub); u32 q = (u32)uv, r = (u32)(uv >> 32); if ((v < 0) != (b < 0)) q = -q; if (v < 0) r = -r; return (u64)r << 32 | q; }
/* Winkelfunktionen mit einfacher Genauigkeit, Fehler um 1e-7 */
/* Koeffizienten aus Cephes (sinf, cosf, atanf) von Stephen L. Moshier */
static float h_sc(float x, int co){ float n = x * 0.636619772367581f; s32 k = (s32)(n + (n < 0 ? -0.5f : 0.5f)); float f = (float)k; x = ((x - f * 1.5703125f) - f * 4.837512969970703125e-4f) - f * 7.549789948768648e-8f; k += co; float y = x * x, r;
    if (k & 1) r = 1.0f + y * (-0.5f + y * (4.166664568298827e-2f + y * (-1.388731625493765e-3f + y * 2.443315711809948e-5f))); else r = x + x * y * (-1.6666654611e-1f + y * (8.3321608736e-3f - y * 1.9515295891e-4f)); return k & 2 ? -r : r; }
static u32 fb(float f){ u32 v; memcpy(&v, &f, 4); return v; } static float bf(u32 v){ float f; memcpy(&f, &v, 4); return f; }
float jit_sc(float x, int co){ return h_sc(x, co); }
static u32 h_sin(u32 a){ return fb(h_sc(bf(a), 0)); } static u32 h_cos(u32 a){ return fb(h_sc(bf(a), 1)); }
static u32 h_atan2(u32 yb, u32 xb){ float y = bf(yb), x = bf(xb), ay = y < 0 ? -y : y, ax = x < 0 ? -x : x, t, a = 0; if (ax == 0 && ay == 0) return xb >> 31 ? (yb & 0x80000000u) | 0x40490FDB : yb; int um = ay > ax; t = um ? ax / ay : ay / ax;
    if (t > 0.4142135623730950f) { a = 0.7853981633974483f; t = (t - 1.0f) / (t + 1.0f); } float z = t * t; a += (((8.05374449538e-2f * z - 1.38776856032e-1f) * z + 1.99777106478e-1f) * z - 3.33329491539e-1f) * z * t + t; if (um) a = 1.5707963267948966f - a; if (xb >> 31) a = 3.14159265358979f - a; return fb(yb >> 31 ? -a : a); }

float jit_atan2(float y, float x){ return bf(h_atan2(fb(y), fb(x))); }

/* --- x87 --- */
#define SLOT(i) FPR[Z.perm[(Z.top + (i)) & 7]]
static void fkonst(int f, u32 bits){ if (!bits) fmv_wx(f, x0); else { li(t1, bits); fmv_wx(f, t1); } }
static int fpu_top(const In *d){                        /* Verschiebung von TOP fuer Befehle, die der Interpreter ausfuehrt */
    int o = d->op & 7, g = d->reg, i = d->rm; if (d->mem) { if ((o == 3 && g == 5) || (o == 7 && (g == 0 || g == 5))) return -1; if ((o == 3 && (g == 7 || g == 3)) || (o == 7 && (g == 3 || g == 7))) return 1; return 0; }
    if (o == 1 && g == 6) return i == 2 ? -1 : i == 1 || i == 3 ? 1 : 0; return 0; }
static void fvergl(int b, int pop){ flt(t0, SLOT(0), b); feq(t1, SLOT(0), b); slli(t0, t0, 8); slli(t1, t1, 14); or(t0, t0, t1); S(1, t0, s0, OFS(fsw), 0x23); Z.top = (u8)((Z.top + pop) & 7); }
static void frechne(int g, int d, int a, int b){ switch (g) { case 0: FOP(0, d, a, b); break; case 1: FOP(8, d, a, b); break; case 4: FOP(4, d, a, b); break; case 5: FOP(4, d, b, a); break; case 6: FOP(12, d, a, b); break; case 7: FOP(12, d, b, a); break; } }
static void lade_f(int f, const In *d, int o){           /* Speicheroperand nach f; o: 0 m32, 1 i32, 2 m64, 3 i16 */
    int im;
    int p = ea(d, &im);
    if (o == 0) { if (schief) { lade(t1, p, im, 4, 0); fmv_wx(f, t1); } else flw(f, p, im); } else if (o == 1) { lade(t1, p, im, 4, 0); fcvt_sw(f, t1); } else if (o == 3) { lade(t1, p, im, 2, 1); fcvt_sw(f, t1); }
    else { lw(a0, p, im); lw(a1, p, im + 4); jal(t0, st_d2f); pool[6].art = 0; fmv_wx(f, a0); } }
static int fpu(const In *d){                            /* 1 = erledigt */
    int o = d->op & 7, g = d->reg, i = d->rm, im, p;
    if (d->mem) switch (o) {
        case 0: case 2: case 4: case 6: { lade_f(ft0, d, o >> 1); if (g == 2 || g == 3) fvergl(ft0, g == 3); else frechne(g, SLOT(0), SLOT(0), ft0); return 1; }
        case 1: if (g == 0) { lade_f(ft0, d, 0); Z.top = (Z.top - 1) & 7; u32 q = cp[-1]; if ((q & 0x7f) == 7) cp[-1] = (q & ~0xf80u) | (u32)SLOT(0) << 7; else fmv(SLOT(0), ft0); return 1; }
            if (g == 2 || g == 3) { p = ea(d, &im); if (schief) { fmv_xw(t2, SLOT(0)); ablage(t2, p, im, 4); } else fsw(SLOT(0), p, im); if (g == 3) Z.top = (Z.top + 1) & 7; return 1; }
            if (g == 5) { p = ea(d, &im); lade(t1, p, im, 2, 0); S(1, t1, s0, OFS(fcw), 0x23); srli(t1, t1, 8); andi(t1, t1, 12); li(t2, 0x1320); srl(t1, t2, t1); andi(t1, t1, 7); w(0x00201073u | (u32)t1 << 15); return 1; }   /* fsrm */
            if (g == 7) { p = ea(d, &im); I(5, t1, s0, OFS(fcw), 3); ablage(t1, p, im, 2); return 1; } return 0;
        case 3: if (g == 0) { lade_f(ft0, d, 1); Z.top = (Z.top - 1) & 7; cp[-1] = (cp[-1] & ~0xf80u) | (u32)SLOT(0) << 7; return 1; }
            if (g == 2 || g == 3) { p = ea(d, &im); fcvt_ws(t2, SLOT(0)); ablage(t2, p, im, 4); if (g == 3) Z.top = (Z.top + 1) & 7; return 1; } return 0;
        case 5: if (g == 0) { lade_f(ft0, d, 2); Z.top = (Z.top - 1) & 7; fmv(SLOT(0), ft0); return 1; }
            if (g == 2 || g == 3) { p = ea(d, &im); mv(t2, p); fmv_xw(a0, SLOT(0)); jal(t0, st_f2d); sw(a0, t2, im); sw(a1, t2, im + 4); if (g == 3) Z.top = (Z.top + 1) & 7; return 1; }
            if (g == 7) { p = ea(d, &im); li(t2, (u32)Z.top << 11); I(5, t1, s0, OFS(fsw), 3); or(t2, t2, t1); ablage(t2, p, im, 2); return 1; } return 0;
        case 7: if (g == 7) { p = ea(d, &im); mv(ra, p); pool[6].art = 0; int f = SLOT(0); fcvt_ws(a0, f); srai(a1, a0, 31); xor(t2, a0, a1); li(t1, 0x7FFFFFFF); u32 *ok = bra(BNE, t2, t1); fmv_xw(a0, f); jal(t0, st_ftol); fix(ok); sw(a0, ra, im); sw(a1, ra, im + 4); Z.top = (Z.top + 1) & 7; return 1; }
            if (g == 0) { lade_f(ft0, d, 3); Z.top = (Z.top - 1) & 7; fmv(SLOT(0), ft0); return 1; } return 0; }
    switch (o) {
    case 0: if (g == 2 || g == 3) fvergl(SLOT(i), g == 3); else frechne(g, SLOT(0), SLOT(0), SLOT(i)); return 1;
    case 4: case 6: if (o == 6 && g == 3) { fvergl(SLOT(1), 2); return 1; } if (g == 2 || g == 3) return 0;
        { static const u8 k[8] = { 0, 1, 2, 3, 5, 4, 7, 6 }; frechne(k[g], SLOT(i), SLOT(i), SLOT(0)); if (o == 6) Z.top = (Z.top + 1) & 7; return 1; }
    case 1: if (g == 0) { int q = SLOT(i); Z.top = (Z.top - 1) & 7; fmv(SLOT(0), q); return 1; }
        if (g == 1) { int a = Z.top, b = (Z.top + i) & 7; u8 t = Z.perm[a]; Z.perm[a] = Z.perm[b]; Z.perm[b] = t; return 1; }
        if (g == 4 && i == 0) { fneg(SLOT(0), SLOT(0)); return 1; } if (g == 4 && i == 1) { fabs_(SLOT(0), SLOT(0)); return 1; } if (g == 4 && i == 4) { fmv_wx(ft0, x0); fvergl(ft0, 0); return 1; }
        if (g == 5) { static const u32 k[7] = { 0x3F800000, 0x40549A78, 0x3FB8AA3B, 0x40490FDB, 0x3E9A209B, 0x3F317218, 0 }; if (i == 7) return 0; Z.top = (Z.top - 1) & 7; fkonst(SLOT(0), k[i]); return 1; }
        if (g == 7 && i >= 6) { fmv_xw(a0, SLOT(0)); leicht(i == 6 ? (void *)h_sin : (void *)h_cos); fmv_wx(SLOT(0), a0); return 1; }
        if (g == 6 && i == 3) { fmv_xw(a0, SLOT(1)); fmv_xw(a1, SLOT(0)); leicht(h_atan2); Z.top = (Z.top + 1) & 7; fmv_wx(SLOT(0), a0); return 1; }
        if (g == 7 && i == 2) { R(0x2c, 7, SLOT(0), SLOT(0), 0, 0x53); return 1; } if (g == 2 && i == 0) return 1; return 0;
    case 2: if (g == 5 && i == 1) { fvergl(SLOT(1), 2); return 1; } return 0;
    case 5: if (g == 0) return 1; if (g == 2 || g == 3) { fmv(SLOT(i), SLOT(0)); if (g == 3) Z.top = (Z.top + 1) & 7; return 1; } if (g == 4 || g == 5) { fvergl(SLOT(i), g == 5); return 1; } return 0;
    case 7: if (g == 4 && i == 0) { vor_schreiben(AX, 0, 0); srli(RX(AX), RX(AX), 16); slli(RX(AX), RX(AX), 16); I(5, t0, s0, OFS(fsw), 3); or(RX(AX), RX(AX), t0); if (Z.top) { li(t0, (u32)Z.top << 11); or(RX(AX), RX(AX), t0); } return 1; } return 0; }
    return 0; }

/* --- Rechenbefehle --- */
/* b: RV-Register oder (bi) Konstante k, bereits vorzeichenrichtig auf 32 Bit */
static void alu(const In *d, int o, int z, int zm, int ziel, int im, int p, int breg, int bi, u32 k){
    /* zm: Ziel liegt im Speicher (p+im), sonst Gastregister ziel */
#ifndef JIT_PRUEF
    if (ziel == SP && !zm && z == 4 && bi && (o == 0 || o == 5)) live = 0;            /* Stapel aufraeumen: die Flags daraus liest niemand */
#endif
    int fl = live, a, r;
    int sg = z == 4 ? 0 : (o == 7 || o == 5 || o == 0) && (fl & ~FZ) ? 1 : (fl || o == 7) ? 1 : 2;      /* obere Bits nur wichtig, wenn Flags gebraucht werden */
    int cin = t2; if (o == 2 && Z.lz.cf == HOME) cin = t3; else if (o == 2 || o == 3) { f_cf(t2); }                /* Uebertrag sichern, bevor Register sich aendern */
    if (!zm && z < 4 && (o == 1 || o == 4 || o == 6) && (z == 1 ? ziel < 4 && lebt[ziel] & 6 : ziel != SP && lebt[ziel] & 4) && (bi || d->mem || d->reg != d->rm)) {      /* Rest des Registers bleibt an Ort und Stelle */
        u32 m = z == 1 ? 255 : 65535, kk = kz[ziel], v = k & m; int g = RX(ziel), rein = !bi && d->mem, b = breg; live = 0; vor_schreiben(ziel, 0, 0); live = fl;
        if (bi) { if (o == 4) v |= ~m; if ((s32)v >= -2048 && (s32)v < 2048) I(o == 1 ? 6 : o == 4 ? 7 : 4, g, g, (int)v, 0x13); else { li(t2, v); if (o == 1) or(g, g, t2); else if (o == 4) and(g, g, t2); else xor(g, g, t2); } kz[ziel] = o == 4 ? kk | ~v : kk & ~v; }
        else if (o == 4) { if (!rein || (~kk & ~m)) { if (z == 1) ori(t2, b, -256); else { w(0xFFFF0000u | (u32)a1 << 7 | 0x37); or(t2, b, a1); } b = t2; } and(g, g, b); kz[ziel] = kk; }
        else { if (!rein) { if (z == 1) andi(t2, b, 255); else { slli(t2, b, 16); srli(t2, t2, 16); } b = t2; } if (o == 1) or(g, g, b); else xor(g, g, b); kz[ziel] = kk & ~m; }
        if (fl) { sext(s10, g, z); Z.lz.zs = REGF; Z.lz.r = s10; Z.lz.cf = Z.lz.of = NULLF; } return; }
    int nurz = o == 7 && bi && z == 1 && fl == FZ; if (nurz) { sg = 0; k &= 255; }
    if (zm && z == 4 && !fl && (o == 0 || o == 1 || o >= 4) && o < 7 && !schief) {      /* Speicher += Wert: Hilfsregister im Wechsel, damit sich mehrere davon ueberlappen koennen */
        static int wechsel; int q = breg != a0 && p != a0 && ++wechsel & 1 ? a0 : t1; int kl = bi && (s32)k > -2048 && (s32)k < 2048; if (bi && !kl) { li(t2, k); breg = t2; } lade(q, p, im, 4, 0);
        if (kl) { if (o == 5) addi(q, q, -(int)k); else I(o == 0 ? 0 : o == 1 ? 6 : o == 4 ? 7 : 4, q, q, (int)k, 0x13); } else switch (o) { case 0: add(q, q, breg); break; case 1: or(q, q, breg); break; case 4: and(q, q, breg); break; case 5: sub(q, q, breg); break; default: xor(q, q, breg); }
        ablage(q, p, im, 4); return; }
    if (zm && p == t0 && fl && o != 7) p = retten(p);      /* die Merker werden vor dem Ablegen in t0 berechnet */
    if (zm) { lade(t1, p, im, z, !nurz); a = t1; } else a = lies(ziel, z, sg, t1);
    if (o == 7) {                                       /* CMP */
        if (!fl) return; int b = breg; if (bi) { if (!k) b = x0; else { li(s11, k); b = s11; } }
        Lz n; n.zs = n.cf = n.of = SUBF; n.z = (u8)z; int ha = halte_neu(a, s10); int hb = bi ? b : halte_neu(b, s11); n.a = (u8)ha; n.b = (u8)hb; n.r = 0; n.dummy = 0; Z.lz = n; return; }
    int ganz = z == 4 && !zm && ziel != SP;             /* Ergebnis direkt im Gastregister */
    if (z == 4 && !zm && ziel == SP) {                  /* ESP: Zeiger bleibt Zeiger */
        if (bi && (o == 0 || o == 5) && !fl) { s32 v = o == 0 ? (s32)k : -(s32)k; vor_schreiben(SP, 0, 0); if (v >= -2048 && v < 2048) addi(ZSP, ZSP, v); else { li(t2, (u32)v); add(ZSP, ZSP, t2); } return; } }
    if (ganz && bi && !(fl & ~(FZ | FS_)) && (o == 0 || o == 5)) {   /* add/sub Register,Konstante: Zeigerspeicher mitfuehren */
        s32 v = o == 0 ? (s32)k : -(s32)k; vor_schreiben(ziel, v, 1); if (v >= -2048 && v < 2048) addi(a, a, v); else { li(t2, (u32)v); add(a, a, t2); } if (fl) setz_res(a); return; }
    if (o == 4 && ganz && bi && !fl && 0) return;
    int klein = bi && (s32)k >= -2048 && (s32)k < 2048 && !(o == 5 && k == 0xFFFFF800u); int b = breg; if (bi && !klein) { int q = (o == 2 || o == 3) ? a0 : t2; li(q, k); b = q; }
    if (ganz) { u32 kk = kz[ziel];
        int kurz = !(fl & FO) && (o == 2 || (o == 0 && (bi || b != a)));
        int braucht = kurz ? 0 : (o == 0 && (fl & (FC | FO))) || (o == 5 && (fl & (FC | FO))) || o == 2 || o == 3; int alt = a, balt = b;
        if (braucht) { mv(s10, a); alt = s10; if (!bi && b == a) balt = s10; else if (!bi) { if (o == 5) b = balt = halte_neu(b, s11); else { mv(s11, b); balt = s11; } } else if (o == 5) { li(s11, k); balt = s11; } if (Z.lz.r == s10 || Z.lz.a == s10 || Z.lz.b == s11) Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; }
        Lz vor = Z.lz; live = 0; vor_schreiben(ziel, 0, 0); live = fl; (void)vor; r = RX(ziel);
        switch (o) {
        case 0: if (klein) addi(r, a, (int)k); else add(r, a, b); break;
        case 1: if (klein) ori(r, a, (int)k); else or(r, a, b); break;
        case 4: if (klein) andi(r, a, (int)k); else and(r, a, b); kz[ziel] = kk | (bi ? ~k : 0); break;
        case 5: if (klein) addi(r, a, -(int)k); else sub(r, a, b); break;
        case 6: if (!bi && b == a) { mv(r, x0); kz[ziel] = ~0u; } else if (klein) xori(r, a, (int)k); else xor(r, a, b); break;
        case 2: case 3: { if (bi && klein) { li(a0, k); balt = a0; } else if (bi) balt = a0;
            if (fl & (FC | FO)) { /* 64-Bit-Rechnung: neuer Uebertrag */
                if (kurz) { add(a0, alt, balt); sltu(a1, a0, alt); add(r, a0, cin); sltu(t3, r, a0); or(t3, t3, a1); }
                else if (o == 2) { if (fl & FO) xor(t4, alt, balt); add(a0, alt, balt); sltu(a1, a0, alt); add(r, a0, cin); sltu(t2, r, a0); or(a1, a1, t2); if (fl & FO) { xor(t0, alt, r); xori(t4, t4, -1); and(t0, t0, t4); srli(t4, t0, 31); } mv(t3, a1); }
                else { mv(t0, balt); sltu(a1, alt, t0); sub(a0, alt, t0); sltu(t1, a0, t2); or(a1, a1, t1); sub(r, a0, t2); if (fl & FO) { xor(t1, alt, r); xor(t0, alt, t0); and(t0, t0, t1); srli(t4, t0, 31); } mv(t3, a1); } }
            else if (o == 2) { add(a0, alt, balt); add(r, a0, cin); } else { sub(a0, alt, balt); sub(r, a0, t2); }
            Z.lz.zs = REGF; Z.lz.r = (u8)r; Z.lz.cf = Z.lz.of = HOME; return; } }
        if (!fl) return;
        if (o == 0) { Z.lz.zs = REGF; Z.lz.r = (u8)r; Z.lz.cf = HOME; Z.lz.of = HOME; if (fl & FC) { if (!kurz) sltu(t3, r, alt); else if (klein) I(3, t3, r, (int)k, 0x13); else sltu(t3, r, b); } if (fl & FO) { if (bi) { li(t2, k); balt = t2; } xor(t0, alt, r); xor(t1, balt, r); and(t0, t0, t1); srli(t4, t0, 31); } }
        else if (o == 5) { if (braucht) { Z.lz.zs = Z.lz.cf = Z.lz.of = SUBF; Z.lz.a = (u8)alt; Z.lz.b = (u8)balt; Z.lz.z = 4; Z.lz.r = 0; } else setz_res(r); }
        else setz_res(r);
        return; }
    /* Speicherziel oder Teilregister: Ergebnis in t2 bzw. s10 */
    r = fl ? s10 : (o == 2 || o == 3) ? a0 : t2;
    int aa = a, bb = b; if (bi && klein) bb = -1;
    if (o == 2 || o == 3) { if (bb < 0) { li(a0, k); bb = a0; }
        if (fl & FO) { mv(t5, aa); xor(t4, aa, bb); if (o == 2) xori(t4, t4, -1); } if ((fl & FC) && z != 4) xor(a1, aa, bb); else if ((fl & FC) && o == 3) sltu(a1, aa, bb);      /* aa kann t1 sein */
        if (o == 2) add(t1, aa, bb); else sub(t1, aa, bb);
        if (fl & FC) { if (z == 4) { if (o == 2) { sltu(a1, t1, bb); add(r, t1, cin); sltu(t2, r, t1); or(t3, a1, t2); } else { sltu(t0, t1, t2); sub(r, t1, t2); or(t3, a1, t0); } } else { if (o == 2) add(r, t1, cin); else sub(r, t1, t2); xor(t3, r, a1); srli(t3, t3, 8 * z); andi(t3, t3, 1); } }      /* a1 = a ^ b: Uebertrag in die Stelle ueber dem Wert */
        else if (o == 2) add(r, t1, cin); else sub(r, t1, t2);
        if (fl & FO) { xor(t5, t5, r); and(t4, t4, t5); srli(t4, t4, 8 * z - 1); andi(t4, t4, 1); }
        Z.lz.cf = Z.lz.of = HOME; }
    else {
        int alt = aa, balt = bb;
        if (o == 5 && (fl & (FC | FO))) { alt = halte(aa == t1 || !jetzt_naechster ? aa : aa, a0); if (alt == a0 && jetzt_naechster == 0) alt = a0; if (bb < 0) { if (k) li(s11, k); balt = k ? s11 : x0; } else { mv(s11, bb); balt = s11; } }
        if (o == 0 && (fl & (FC | FO))) { if (z == 4) mv(a0, aa); }
        switch (o) { case 0: if (bb < 0) addi(r, aa, (int)k); else add(r, aa, bb); break; case 1: if (bb < 0) ori(r, aa, (int)k); else or(r, aa, bb); break; case 4: if (bb < 0) andi(r, aa, (int)k); else and(r, aa, bb); break;
            case 5: if (bb < 0) addi(r, aa, -(int)k); else sub(r, aa, bb); break; case 6: if (bb < 0) xori(r, aa, (int)k); else xor(r, aa, bb); break; }
        if (fl) { if (o == 0) { Z.lz.cf = Z.lz.of = HOME; if (fl & FC) { if (z == 4) sltu(t3, r, a0); else { /* nullerweitert addieren */ slli(t0, aa, 32 - 8 * z); if (bb < 0) { li(a1, k << (32 - 8 * z)); } else slli(a1, bb, 32 - 8 * z); add(a1, a1, t0); sltu(t3, a1, t0); } } if (fl & FO) { if (bb < 0) { li(a1, k); bb = a1; } xor(t0, z == 4 ? a0 : aa, r); xor(a1, bb, r); and(t0, t0, a1); srli(t4, t0, 8 * z - 1); andi(t4, t4, 1); } }
            else if (o == 5 && (fl & (FC | FO))) { if (fl & FC) sltu(t3, alt == a0 ? a0 : aa, balt); if (fl & FO) { sext(t0, r, z); slt(a1, alt == a0 ? a0 : aa, balt); srli(t0, t0, 31); xor(t4, t0, a1); } Z.lz.cf = Z.lz.of = HOME; }
            else Z.lz.cf = Z.lz.of = NULLF; } }
    if (zm) ablage(r, p, im, z); else schreib_neu(ziel, r, z, 0);
    if (fl) { if (z < 4) sext(s10, r, z); Z.lz.zs = REGF; Z.lz.r = s10; }
}
/* Operand b holen: Register/Speicher nach t2 */
static void incdec(const In *d, int z, int neg, int zm, int ziel, int im, int p){
    int fl = live; if ((fl & FC) && Z.lz.cf != HOME) { f_cf(t3); } Z.lz.cf = HOME;
    if (z == 4 && !zm) { if (ziel == SP) { addi(ZSP, ZSP, neg ? -1 : 1); return; } int l = live; live = 0; vor_schreiben(ziel, neg ? -1 : 1, 1); live = l; int r = RX(ziel); if (fl & FO) mv(t2, r); addi(r, r, neg ? -1 : 1); if (fl & ~FC) { Z.lz.zs = REGF; Z.lz.r = (u8)r; Z.lz.of = HOME; if (fl & FO) { if (neg) xori(t0, r, -1), and(t0, t0, t2); else xori(t0, t2, -1), and(t0, t0, r); srli(t4, t0, 31); } } return; }
    int a; if (zm) { lade(t1, p, im, z, 0); a = t1; } else a = lies(ziel, z, 2, t1); int r = (fl & ~FC) ? s10 : t2; if (fl & FO) mv(t2, a); addi(r, a, neg ? -1 : 1);
    if (fl & FO) { if (neg) xori(a0, r, -1), and(a0, a0, t2); else xori(a0, t2, -1), and(a0, a0, r); srli(t4, a0, 8 * z - 1); andi(t4, t4, 1); }
    if (zm) ablage(r, p, im, z); else schreib_neu(ziel, r, z, 0);
    if (fl & ~FC) { sext(s10, r, z); Z.lz.zs = REGF; Z.lz.r = s10; Z.lz.of = HOME; } }
/* Schieben um Konstante n (1..31) oder CL */
static int schiebe(const In *d, int z, int o, int cl, u32 n, int zm, int ziel, int im, int p){
    int fl = live, b = 8 * z; if (o == 3 && !cl && n == 1 && z == 4 && !zm && ziel != SP && !(live & FO)) { f_cf(t2); int l = live; if ((l & (FZ | FS_ | FP)) && Z.lz.zs != HOME) f_res(t5); live = 0; vor_schreiben(ziel, 0, 0); live = l; int r = RX(ziel); andi(t3, r, 1); srli(r, r, 1); slli(t2, t2, 31); or(r, r, t2); Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; return 1; }
    if (o == 2 || o == 3) return 0; if (o == 6) o = 4;
    if (cl && fl && !(fl & FO) && z == 4 && !zm && ziel != SP && ziel != CX && o != 0 && o != 1) {      /* Zahl 0 laesst alle Flags stehen */
        f_cf(t3); if (Z.lz.zs != HOME) f_res(t5); live = 0; vor_schreiben(ziel, 0, 0); live = fl; kz[ziel] = 0; Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; int g = RX(ziel);
        andi(t2, RX(CX), 31); u32 *null = bra(BEQ, t2, x0); if (o == 4) sub(t0, x0, t2); else addi(t0, t2, -1); srl(t3, g, t0); andi(t3, t3, 1);
        if (o == 4) sll(g, g, t2); else if (o == 5) srl(g, g, t2); else sra(g, g, t2); mv(t5, g); fix(null); return 1; }
    if (cl && (fl & (FC | FO))) return 0; if (!cl) { n &= 31; if (!n) { return 1; } }
    if (o < 2 && z == 4 && zm) return 0; if (o < 2 && zm && p == t0) p = retten(p); if ((fl & FO) && !(o == 7 && n == 1) && o != 0) return 0; if (o < 2 && (fl & (FC | FO)) ) return 0; if (o < 2 && cl && z != 4) return 0;
    int sg = o == 7 ? 1 : o == 5 || o < 2 ? 0 : 2; if (z == 4) sg = 0; int a; if (zm) { lade(t1, p, im, z, sg == 1); a = t1; } else a = lies(ziel, z, sg, t1);
    if (o < 2) { if (cl) { andi(t2, RX(CX), 31); sub(a0, x0, t2); if (o == 0) { sll(t0, a, t2); srl(a0, a, a0); } else { srl(t0, a, t2); sll(a0, a, a0); } or(t2, t0, a0); } else { n &= (u32)b - 1; if (!n) return 1; if (o == 0) { slli(t0, a, n); srli(t2, a, b - (int)n); } else { srli(t0, a, n); slli(t2, a, b - (int)n); } or(t2, t2, t0); } Lz m = Z.lz; (void)m; if (zm) ablage(t2, p, im, z); else schreib(ziel, t2, z, 0); return 1; }
    if (fl & FC) { if (n > (u32)b) return 0; if (o == 4) srli(t3, a, b - (int)n); else srli(t3, a, (int)n - 1); andi(t3, t3, 1); }
    int r = z == 4 && !zm && ziel != SP ? RX(ziel) : fl & (FZ | FS_ | FP) ? s10 : t2;
    u32 kk = z == 4 && !zm ? kz[ziel] : 0; if (r == RX(ziel) && z == 4 && !zm) { int l = live; live = 0; vor_schreiben(ziel, 0, 0); live = l; if (!cl) kz[ziel] = o == 5 ? (kk >> n) | ~(~0u >> n) : o == 4 ? (kk << n) | ((1u << n) - 1) : 0; }
    if (cl) { int c = RX(CX); if (o == 4) sll(r, a, c); else if (o == 5) srl(r, a, c); else sra(r, a, c); if (z < 4 && o == 4) { /* cl >= 16: Rest ist 0, passt */ } } else if (o == 4) slli(r, a, n); else if (o == 5) srli(r, a, n); else srai(r, a, n);
    if (r != RX(ziel) || z != 4 || zm) { if (zm) ablage(r, p, im, z); else schreib_neu(ziel, r, z, 0); }
    if (fl) { if (z < 4 && r == s10) sext(s10, s10, z); Z.lz.zs = REGF; Z.lz.r = (u8)r; Z.lz.cf = HOME; Z.lz.of = NULLF; } return 1; }

/* memmove rueckwaerts: einzige Stelle mit gesetztem DF, zwischen STD und CLD */
static int rueck(u32 ip){ return ip - DF_AB < DF_BIS - DF_AB; }
/* Befehle, deren Operand das Spiel zur Laufzeit umschreibt: Er wird bei jeder Ausfuehrung aus dem Befehl selbst gelesen */
static void aus_code(int r, u32 a, int z, int sg){ int im, p, s = schief;
    if (z == 4 && a & 1) { u32 h = (u32)gm + a; int k = (int)(h & 3) * 8; p = seite_k(h & ~3u, &im); int i = hilf(p), x = PR[i]; pool[i].art = 0; lw(x, p, im + 4); lw(r, p, im); slli(x, x, 32 - k); srli(r, r, k); or(r, r, x); return; }      /* aus zwei ganzen Worten */
    p = seite_k((u32)gm + a, &im); schief = z == 1 ? 0 : a & 1 ? 3 : a & 2 ? 2 : 0; lade(r, p, im, z, sg); schief = s; }
static void alu(const In *d, int o, int z, int zm, int ziel, int im, int p, int breg, int bi, u32 k);
static int stelle(const In *d){
    if (d->esc) return 0;
    if (d->op == 0x03 && d->base < 0 && d->osz == 4 && d->reg != SP) {      /* add reg,[N] oder add reg,[idx*4+N] */
        aus_code(t2, d->ip + (d->idx >= 0 ? 3 : 2), 4, 0); add(t2, t2, s1); if (d->idx >= 0) { slli(t1, RX(d->idx), d->sc); add(t2, t2, t1); } I(2, t2, t2, 0, 3); alu(d, 0, 4, 0, d->reg, 0, 0, t2, 0, 0); return 1; }
    if ((d->op == 0x81 || d->op == 0x80) && !d->mem && (d->reg == 0 || d->reg == 2) && d->osz == 4) {      /* add/adc reg,imm */
        int z = d->op == 0x80 ? 1 : 4; if (z == 4 && d->rm == SP) return 0; aus_code(a0, d->ip + 2, z, 1); alu(d, d->reg, z, 0, d->rm, 0, 0, a0, 0, 0); return 1; }
    return 0; }
/* Kopierleiter ab a: r1 = [q]; r2 = [t+q]; q += 4; [z] = r1; [t+z] = r2; z += 4 und das mindestens dreimal gleich. Alle Stufen bis auf die
 * letzte werden ein Scheinbefehl (0F 0F, imm = Stufen), die letzte bleibt, wie sie ist: Sie setzt Register und Flags */
static int leiter(In *d, u32 a){
    if (gm[a] != 0x8B || a + 64 - LO >= N_IP) return 0; In e[6]; u32 b = a; for (int i = 0; i < 6; i++) { dec(&e[i], b); b += e[i].len; if (e[i].esc || (i % 3 < 2 ? e[i].seg || e[i].osz != 4 || !e[i].mem || e[i].disp || e[i].sc || e[i].op != (i < 3 ? 0x8B : 0x89) : e[i].mem || e[i].op != 0x83 || e[i].reg || e[i].imm != 4 || e[i].osz != 4)) return 0; }
    int q = e[0].base, z = e[3].base, x = e[0].reg, y = e[1].reg, t = e[1].base == q ? e[1].idx : e[1].base; if (q < 0 || z < 0 || t < 0 || q == z || t == q || t == z || e[0].idx >= 0 || e[3].idx >= 0 || x == y || x == q || x == z || x == t || y == q || y == z || y == t || q == SP || z == SP || t == SP || x == SP || y == SP) return 0;
    if ((e[1].base == q ? e[1].idx : e[1].idx == q ? e[1].base : -1) != t || (e[4].base == z ? e[4].idx : e[4].idx == z ? e[4].base : -1) != t || e[2].rm != q || e[5].rm != z || e[3].reg != x || e[4].reg != y) return 0;
    u32 l = b - a, k = 1; while (k < 200 && b + l - LO < N_IP && !memcmp(gm + a, gm + b, l)) k++, b += l; if (k < 3) return 0;
    k--; memset(d, 0, sizeof *d); d->ip = a; d->len = (u8)l; d->esc = 1; d->op = 0x0F; d->imm = k; d->imm2 = (u16)l; d->base = (s8)z; d->idx = (s8)q; d->reg = (u8)t; d->rm = (u8)(x | y << 4); return 1; }
/* Kopierschleife ab a: ein Doppelwort laden, ablegen, beide Zeiger um 4 weiter, LOOP zurueck nach a. Aus welchen Befehlen sie besteht, ist gleich (MOV und ADD oder LODSD, STOSD),
 * auch ein Segment vor einem der Zeiger. Vor dem ersten Befehl kopiert h_movsd alles bis auf den letzten Durchgang, in Stuecken von hoechstens 16 KB, damit Unterbrechungen nicht warten;
 * der letzte laeuft wie geschrieben und setzt Register und Flags */
static void kopierschleife(u32 a){
    int q = -1, z = -1, sq = 0, sz = 0, wq = 0, wz = 0; u32 b = a; if (a + 24 - LO >= N_IP) return;
    for (int i = 0; ; i++) { In d; dec(&d, b); b += d.len; if (i > 4 || d.esc || d.osz != 4 || d.rep || (d.a16 && !d.mem) || BIT(b_stelle, d.ip) || rueck(d.ip)) return;
        if (d.op == 0xE2) { if (d.imm != a || wq != 4 || wz != 4) return; break; }
        if (d.op == 0xAD && q < 0 && !d.seg) q = SI, wq = 4;
        else if (d.op == 0xAB && q >= 0 && z < 0 && !d.seg) z = DI, wz = 4;
        else if ((d.op == 0x8B || d.op == 0x89) && d.mem && !d.a16 && d.reg == AX && d.base >= 0 && d.idx < 0 && !d.disp) { if (d.op == 0x8B ? q >= 0 : q < 0 || z >= 0) return; if (d.op == 0x8B) q = d.base, sq = (int)d.seg; else z = d.base, sz = (int)d.seg; }
        else if (d.op == 0x83 && !d.mem && !d.reg && d.imm == 4) { if (d.rm == q && !wq) wq = 4; else if (d.rm == z && !wz) wz = 4; else return; }
        else return; }
    if (q == z || q == AX || z == AX || q == CX || z == CX || q == SP || z == SP) return;
    li(t0, 32); u32 *kurz = bra(BLTU, RX(CX), t0); addi(a2, RX(CX), -1); li(t0, 4096); u32 *passt = bra(BGEU, t0, a2); mv(a2, t0); fix(passt);
    add(a0, RX(z), s1); add(a1, RX(q), s1); if (sz) { lw(t1, s0, OFS(sb) + 4 * (sz - 1)); add(a0, a0, t1); } if (sq) { lw(t1, s0, OFS(sb) + 4 * (sq - 1)); add(a1, a1, t1); }
    slli(t0, a2, 2); add(RX(z), RX(z), t0); add(RX(q), RX(q), t0); sub(RX(CX), RX(CX), a2); leicht(h_movsd); fix(kurz); }
#define WEITE(d) ((d)->esc && (d)->op == 0x0F ? (d)->imm * (d)->imm2 : (d)->len)
/* ein Befehl; 0 = kann nur der Interpreter, 2 = Block endet */
/* Segmentregister: meist kommt der Wert wieder hinein, der schon drin ist, dann ist nichts zu tun */
static void h_seg(u32 i, u32 sel){ cpu_seg((int)i, sel); }
static int seg_befehl(const In *d, int n){
    int op = d->op, i = -1, pop = 0; if (d->osz == 2 && op != 0x8E && op != 0x8C) return 0;
    if (d->esc ? op == 0xA0 || op == 0xA8 : op == 0x06 || op == 0x0E || op == 0x16 || op == 0x1E) { i = d->esc ? (op == 0xA0 ? FS : GS) : op >> 3; I(5, t2, s0, OFS(s) + 2 * i, 3); addi(ZSP, ZSP, -4); sw(t2, ZSP, 0); return 1; }
    if (d->esc ? op == 0xA1 || op == 0xA9 : op == 0x07 || op == 0x17 || op == 0x1F) { i = d->esc ? (op == 0xA1 ? FS : GS) : op >> 3; pop = 1; }
    else if (d->esc) return 0; else if (op == 0x8C && d->mem) { int im, p = ea(d, &im); I(5, t2, s0, OFS(s) + 2 * d->reg, 3); schief = 1; ablage(t2, p, im, 2); return 1; }
    else if (op == 0x8C) { if (d->rm == SP) return 0; I(5, t2, s0, OFS(s) + 2 * d->reg, 3); schreib(d->rm, t2, d->osz, 1); return 1; }
    else if (op == 0x8E && d->reg != CS) i = d->reg; else return 0;
    alle_daheim(live_in | live); fpu_ordnen();
    if (pop) I(5, t2, ZSP, 0, 3); else if (d->mem) { int im, p = ea(d, &im); schief = 1; lade(t2, p, im, 2, 0); } else { if (d->rm == SP) return 0; slli(t2, RX(d->rm), 16); srli(t2, t2, 16); }
    I(5, t0, s0, OFS(s) + 2 * i, 3); u32 *gleich = bra(BEQ, t0, t2); if (pop) addi(ZSP, ZSP, 4); li(a0, (u32)i); mv(a1, t2); leicht(h_seg);
    if (i == ES || i == DS) { lw(t0, s0, OFS(sb) + 4 * ES); lw(t1, s0, OFS(sb) + 4 * DS); or(t0, t0, t1); u32 *p = bra(BEQ, t0, x0); zaehl(n); raus(d->ip + d->len); fix(p); }
    if (!pop) { fix(gleich); return 1; } u32 *fertig = bra(BEQ, x0, x0); fix(gleich); addi(ZSP, ZSP, 4); fix(fertig); return 1; }
#define UM 9                                           /* LOOP mit umgekehrter Bedingung: springt, wenn die Schleife fertig ist */
static int befehl(const In *d, int n){
    int op = d->op, z = op & 1 ? d->osz : 1, im = 0, p = 0; u32 nip = d->ip + d->len;
    if (BIT(b_stelle, d->ip)) return stelle(d);
    if (seg_befehl(d, n)) return 1;
    if (d->esc && op == 0x0F) { int z = d->base, q = d->idx; u32 l = d->imm * 4; add(a0, RX(z), s1); add(a1, RX(q), s1); mv(a2, RX(d->reg)); li(a3, d->imm); vor_schreiben(z, 0, 0); vor_schreiben(q, 0, 0); vor_schreiben(d->rm & 15, 0, 0); vor_schreiben(d->rm >> 4, 0, 0); addi(RX(z), RX(z), (int)l); addi(RX(q), RX(q), (int)l); leicht(h_leiter); return 1; }
#define P() (p = d->mem ? ea(d, &im) : 0)
    if (d->esc) {
        if ((op & 0xF0) == 0x80) { int o, a, b; beding(op & 15, &o, &a, &b); seitwaerts(o, a, b, d->imm, n); return 1; }
        if ((op & 0xF0) == 0x90) { int o, a, b; P(); if (p == t0) { mv(a0, t0); p = a0; } beding(op & 15, &o, &a, &b);
            switch (o) { case BEQ: case BNE: if (b != x0) { xor(t2, a, b); a = t2; } if (o == BEQ) seqz(t2, a); else snez(t2, a); break; case BLT: slt(t2, a, b); break; case BGE: slt(t2, a, b); xori(t2, t2, 1); break; case BLTU: sltu(t2, a, b); break; default: sltu(t2, a, b); xori(t2, t2, 1); }
            if (d->mem) ablage(t2, p, im, 1); else schreib(d->rm, t2, 1, 1); return 1; }
        switch (op) {
        case 0xB6: case 0xB7: case 0xBE: case 0xBF: { int zz = op & 1 ? 2 : 1, sg = op >= 0xBE, a; if (d->osz == 2) { if (d->mem) { P(); lade(t2, p, im, zz, sg); a = t2; } else a = lies(d->rm, zz, sg, t2); schreib(d->reg, a, 2, !sg); return 1; } if (d->mem) { P(); int r = d->reg == SP ? t2 : RX(d->reg); vor_schreiben(d->reg, 0, 0); lade(r, p, im, zz, sg); if (r == t2) schreib(d->reg, t2, 4, 1); } else { a = lies(d->rm, zz, sg, t2); schreib(d->reg, a, 4, 1); } if (!sg) kz[d->reg] = zz == 1 ? 0xFFFFFF00u : 0xFFFF0000u; return 1; }
        case 0xAF: { if (d->osz == 2 || (live & (FC | FO))) return 0; int b; if (d->mem) { P(); lade(t2, p, im, 4, 0); b = t2; } else b = lies(d->rm, 4, 0, t2); if (d->reg == SP) return 0; vor_schreiben(d->reg, 0, 0); mul(RX(d->reg), RX(d->reg), b); if (live) setz_res(RX(d->reg)); return 1; }
        case 0xA4: case 0xAC: { u32 k = d->imm & 31; if (!k) return 1; if ((live & (FC | FO)) || d->osz == 2 || d->reg == SP) return 0; int a; if (d->mem) { P(); lade(t1, p, im, 4, 0); a = t1; } else a = lies(d->rm, 4, 0, t1); int y = RX(d->reg);
            if (op == 0xA4) { slli(t2, a, k); srli(a0, y, 32 - (int)k); } else { srli(t2, a, k); slli(a0, y, 32 - (int)k); } if (!d->mem && !live && d->rm != SP) { vor_schreiben(d->rm, 0, 0); or(RX(d->rm), t2, a0); return 1; } or(t2, t2, a0); if (live) mv(s10, t2); if (d->mem) ablage(t2, p, im, 4); else schreib_neu(d->rm, t2, 4, 1); if (live) setz_res(s10); return 1; }
        case 0xC8 ... 0xCF: { int g = op & 7; if (g == SP || d->osz == 2) return 0; int r = RX(g); vor_schreiben(g, 0, 0); li(a0, 0x00FF00FF); srli(t1, r, 8); and(t1, t1, a0); and(t2, r, a0); slli(t2, t2, 8); or(t1, t1, t2); srli(t2, t1, 16); slli(r, t1, 16); or(r, r, t2); return 1; } }
        return 0; }
    if (op >= 0xD8 && op <= 0xDF) return fpu(d);
    if (op < 0x40 && (op & 7) < 4 && (op >> 3 == 1 || op >> 3 == 4) && !d->mem && d->rm == d->reg && !(z == 4 && d->reg == SP)) {      /* or/and r,r: aendert nur Flags */
        if (live) setz_res(halte_neu(lies(d->reg, z, z == 2 || (z == 1 && live != FZ), t1), s10)); return 1; }
    if (op < 0x40 && (op & 7) < 6) { int o = op >> 3, sg = z == 4 ? 0 : live || o == 7 ? 1 : 2;
        switch (op & 7) {
        case 0: case 1: { P(); if (o == 6 && !d->mem && d->reg == d->rm && z < 4) { vor_schreiben(z == 1 && d->rm > 3 ? d->rm - 4 : d->rm, 0, 0); } if (d->mem) { int b = lies(d->reg, z, sg, t2); if (o == 2 || o == 3) { mv(a0, b); b = a0; } alu(d, o, z, 1, 0, im, p, b, 0, 0); } else { int b = lies(d->reg, z, sg, t2); if ((o == 2 || o == 3) && b == t2) { mv(a0, b); b = a0; } alu(d, o, z, 0, d->rm, 0, 0, b, 0, 0); } return 1; }
        case 2: case 3: { int b, q = o == 2 || o == 3 ? a0 : t2; if (d->mem) { P(); lade(q, p, im, z, o != 1 && o != 4 && o != 6); b = q; } else b = lies(d->rm, z, sg, q); alu(d, o, z, 0, d->reg, 0, 0, b, 0, 0); return 1; }
        default: alu(d, o, z, 0, AX, 0, 0, 0, 1, z == 1 ? (u32)(s32)(s8)d->imm : z == 2 ? (u32)(s32)(s16)d->imm : d->imm); return 1; } }
    switch (op) {
    case 0x40 ... 0x4F: incdec(d, d->osz, op >> 3 & 1, 0, op & 7, 0, 0); return 1;
    case 0x50 ... 0x57: { if (d->osz == 2) return 0; int r = gwert(op & 7, t1); addi(ZSP, ZSP, -4); sw(r, ZSP, 0); return 1; }
    case 0x58 ... 0x5F: { if (d->osz == 2) return 0; int g = op & 7; vor_schreiben(g, 0, 0); if (g == SP) { lw(t1, ZSP, 0); add(ZSP, t1, s1); return 1; } lw(RX(g), ZSP, 0); addi(ZSP, ZSP, 4); return 1; }
    case 0x60: if (d->osz == 2) return 0; sub(t1, ZSP, s1); addi(ZSP, ZSP, -32); for (int i = 0; i < 8; i++) sw(i == SP ? t1 : RX(i), ZSP, 28 - 4 * i); return 1;
    case 0x61: if (d->osz == 2) return 0; for (int i = 0; i < 8; i++) if (i != SP) vor_schreiben(i, 0, 0); for (int i = 0; i < 8; i++) if (i != SP) lw(RX(i), ZSP, 28 - 4 * i); addi(ZSP, ZSP, 32); return 1;
    case 0xFC: sw(x0, s0, OFS(df)); return 1;
    case 0xFA: sw(x0, s0, OFS(iff)); return 1;
    case 0xFB: li(t0, 1); sw(t0, s0, OFS(iff)); return 1;
    case 0x68: case 0x6A: { int r = x0; if (d->imm) { li(t1, d->imm); r = t1; } addi(ZSP, ZSP, -4); sw(r, ZSP, 0); return 1; }
    case 0x69: case 0x6B: { if (d->osz == 2 || (live & (FC | FO)) || d->reg == SP) return 0; int b; if (d->mem) { P(); lade(t2, p, im, 4, 0); b = t2; } else b = lies(d->rm, 4, 0, t2); li(t1, d->imm); vor_schreiben(d->reg, 0, 0); mul(RX(d->reg), b, t1); if (live) setz_res(RX(d->reg)); return 1; }
    case 0x70 ... 0x7F: { int o, a, b; beding(op & 15, &o, &a, &b); seitwaerts(o, a, b, d->imm, n); return 1; }
    case 0x80: case 0x81: case 0x83: { P(); u32 k = z == 1 ? (u32)(s32)(s8)d->imm : z == 2 ? (u32)(s32)(s16)d->imm : d->imm; alu(d, d->reg, z, d->mem, d->rm, im, p, 0, 1, k); return 1; }
    case 0x84: case 0x85: case 0xA8: case 0xA9: { if (!live) return 1; int sg = z == 4 ? 0 : live & (FS_ | FP) ? 1 : 0, a, b; u32 k = 0; int bi = op >= 0xA8;
        if (bi) { a = lies(AX, z, sg, t1); k = z == 4 ? d->imm : z == 2 ? (sg ? (u32)(s32)(s16)d->imm : d->imm & 65535) : sg ? (u32)(s32)(s8)d->imm : d->imm & 255; b = 0; }
        else { if (d->mem) { P(); lade(t1, p, im, z, sg); a = t1; } else a = lies(d->rm, z, sg, t1); if (!d->mem && d->rm == d->reg) { setz_res(halte(a, s10)); Z.lz.z = 4; return 1; } b = lies(d->reg, z, sg, t2); }
        int r = jetzt_naechster ? t2 : s10; if (bi) { if ((s32)k >= -2048 && (s32)k < 2048) andi(r, a, (int)k); else { li(t2, k); and(r, a, t2); } } else and(r, a, b); setz_res(r); return 1; }
    case 0x86: case 0x87: { if (z == 1 && !d->mem && (d->rm ^ d->reg) == 4) { int g = d->rm & 3, r = RX(g); u32 k = kz[g]; int oben = (lebt[g] & 4) && (~k & 0xFFFF0000u); vor_schreiben(g, 0, 0);      /* AL <-> AH */
            andi(t1, r, 255); slli(t1, t1, 8); srli(t2, r, 8); andi(t2, t2, 255); or(t1, t1, t2); if (oben) { srli(r, r, 16); slli(r, r, 16); or(r, r, t1); } else { mv(r, t1); kz[g] = 0xFFFF0000u; } return 1; }
        if (d->mem) { P(); int a = lies(d->reg, z, 0, t2); mv(t2, a); lade(a0, p, im, z, 0); ablage(t2, p, im, z); schreib(d->reg, a0, z, 1); } else { mv(a0, lies(d->rm, z, 0, t1)); mv(t2, lies(d->reg, z, 0, t2)); schreib(d->rm, t2, z, 1); schreib(d->reg, a0, z, 1); } return 1; }
    case 0x88: case 0x89: { if (d->mem) { P(); int v = lies(d->reg, z, 2, t2); ablage(v, p, im, z); } else if (z == 4) { int v = gwert(d->reg, t2); u32 k = d->reg == SP ? 0 : kz[d->reg]; if (d->rm == SP && d->reg == BP && 0) return 0; schreib(d->rm, v, 4, 1); kz[d->rm] = d->rm == SP ? 0 : k; } else schreib(d->rm, lies(d->reg, z, 0, t2), z, 1); return 1; }
    case 0x8A: case 0x8B: { if (d->mem) { P(); if (z == 4 && d->reg != SP) { vor_schreiben(d->reg, 0, 0); if (schief == 1 && !(lebt[d->reg] & 4)) { int k = lebt[d->reg] & 2 ? 2 : 1; lade(RX(d->reg), p, im, k, 0); kz[d->reg] = k == 2 ? 0xFFFF0000u : 0xFFFFFF00u; return 1; } lade(RX(d->reg), p, im, 4, 0); } else if (z == 1 && d->reg < 4 && (!(~kz[d->reg] & 0xFFFFFF00u) || !(lebt[d->reg] & 6))) { u32 k = lebt[d->reg] & 6 ? kz[d->reg] : 0xFFFFFF00u; vor_schreiben(d->reg, 0, 0); lade(RX(d->reg), p, im, 1, 0); kz[d->reg] = k & 0xFFFFFF00u; } else { lade(t2, p, im, z, 0); schreib(d->reg, t2, z, 1); } } else if (z == 4) { int v = gwert(d->rm, t2); u32 k = d->rm == SP ? 0 : kz[d->rm]; schreib(d->reg, v, 4, 1); if (d->reg != SP) kz[d->reg] = k; } else schreib(d->reg, lies(d->rm, z, 0, t2), z, 1); return 1; }
    case 0x8D: { if (d->osz == 2) return 0; if (d->reg == SP) { if (d->base == SP && d->idx < 0 && d->disp >= -2048 && d->disp < 2048) { addi(ZSP, ZSP, d->disp); return 1; } eawert(d, t2); schreib(SP, t2, 4, 1); return 1; }
        if (d->base == d->reg && d->idx < 0 && d->disp >= -2048 && d->disp < 2048) { if (d->disp) { vor_schreiben(d->reg, d->disp, 1); addi(RX(d->reg), RX(d->reg), d->disp); } return 1; }
        { int l = live; if (Z.lz.r == RX(d->reg) || Z.lz.a == RX(d->reg) || Z.lz.b == RX(d->reg)) { eawert(d, t2); schreib(d->reg, t2, 4, 1); } else { vor_schreiben(d->reg, 0, 0); eawert(d, RX(d->reg)); } live = l; } return 1; }
    case 0x8F: { if (d->osz == 2 || (d->mem && (d->base == SP || d->idx == SP))) return 0; if (d->mem) { P(); lw(t2, ZSP, 0); ablage(t2, p, im, 4); addi(ZSP, ZSP, 4); } else return 0; return 1; }
    case 0x90: case 0x9B: return 1;
    case 0x91 ... 0x97: { if (d->osz == 2 || (op & 7) == SP) return 0; int g = op & 7; u32 ka = kz[AX], kb = kz[g]; vor_schreiben(AX, 0, 0); vor_schreiben(g, 0, 0); mv(t2, RX(AX)); mv(RX(AX), RX(g)); mv(RX(g), t2); kz[AX] = kb; kz[g] = ka; return 1; }
    case 0x98: if (d->osz == 2) return 0; vor_schreiben(AX, 0, 0); sext(RX(AX), RX(AX), 2); return 1;
    case 0x99: if (d->osz == 2) return 0; vor_schreiben(DX, 0, 0); srai(RX(DX), RX(AX), 31); return 1;
    case 0x9E: if (live & (FS_ | FP)) return 0; srli(t1, RX(AX), 8); if (live & FC) andi(t3, t1, 1); if (live & FZ) { andi(t5, t1, 0x40); xori(t5, t5, 0x40); } if ((live & FO) && Z.lz.of != HOME) f_of(t4); Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; return 1;
    case 0xA0: case 0xA1: { P(); if (z == 4) { vor_schreiben(AX, 0, 0); lade(RX(AX), p, im, 4, 0); } else { lade(t2, p, im, z, 0); schreib(AX, t2, z, 1); } return 1; }
    case 0xA2: case 0xA3: P(); ablage(RX(AX), p, im, z); return 1;
    case 0xA4: case 0xA5: case 0xAA: case 0xAB: case 0xAE: { if ((d->osz == 2 && (op != 0xAB || d->rep)) || d->seg || (d->rep && op == 0xAE && live) || rueck(d->ip)) return 0; if (!d->rep) { if (op == 0xAE) return 0; int zi = op & 1 ? d->osz : 1; if (zi == 2) schief = 1; s32 o1, o2; int q = 0; if (op < 0xA8) { q = zeiger(SI, &o1); lade(t2, q, o1, zi, 0); q = t2; } else q = RX(AX); int p2 = zeiger(DI, &o2); ablage(q, p2, o2, zi); vor_schreiben(DI, zi, 1); addi(RX(DI), RX(DI), zi); if (op < 0xA8) { vor_schreiben(SI, zi, 1); addi(RX(SI), RX(SI), zi); } return 1; }   /* DF ist im Spiel immer 0, STD/CLD-Stellen sind Interpretersache */
        s32 fest = op == 0xA5 ? cxk : -1; if (op == 0xAE && d->rep != 0xF2) return 0; vor_schreiben(DI, 0, 0); vor_schreiben(CX, 0, 0); if (op < 0xA8) vor_schreiben(SI, 0, 0);
        add(a0, RX(DI), s1); if (op < 0xA8) add(a1, RX(SI), s1); else mv(a1, RX(AX)); mv(a2, RX(CX));
        if (op == 0xAE) { mv(s10, RX(CX)); leicht(h_scasb); sub(t0, s10, a0); add(RX(DI), RX(DI), t0); mv(RX(CX), a0); return 1; }
        if (op & 1) { slli(t0, RX(CX), 2); add(RX(DI), RX(DI), t0); if (op < 0xA8) add(RX(SI), RX(SI), t0); } else { add(RX(DI), RX(DI), RX(CX)); if (op < 0xA8) add(RX(SI), RX(SI), RX(CX)); }
        if (fest > 0) {                          /* kleine Struktur fester Groesse: direkt kopieren, wenn ausgerichtet */
            static const u8 T4[4] = { t0, t1, t2, a2 }; or(t0, a0, a1); andi(t0, t0, 3); sub(t1, a0, a1); I(3, t1, t1, 16, 0x13); or(t0, t0, t1); u32 *kr = bra(BNE, t0, x0);      /* krumm oder dicht hintereinander */
            for (int i = 0; i < fest; i += 4) { int m = fest - i < 4 ? fest - i : 4; for (int j = 0; j < m; j++) lw(T4[j], a1, 4 * (i + j)); for (int j = 0; j < m; j++) sw(T4[j], a0, 4 * (i + j)); }
            u32 *weiter = bra(BEQ, x0, x0); fix(kr); leicht(h_movsd); fix(weiter); pool_leer(); mv(RX(CX), x0); return 1; }
        leicht(op == 0xA4 ? (void *)h_movsb : op == 0xA5 ? (void *)h_movsd : op == 0xAA ? (void *)h_stosb : (void *)h_stosd); mv(RX(CX), x0); return 1; }
    case 0xAC: case 0xAD: { if (d->rep || d->seg || rueck(d->ip)) return 0; s32 o; int q = zeiger(SI, &o); if (z == 4) { vor_schreiben(AX, 0, 0); lade(RX(AX), q, o, 4, 0); } else { lade(t2, q, o, z, 0); schreib(AX, t2, z, 1); } vor_schreiben(SI, z, 1); addi(RX(SI), RX(SI), z); return 1; }
    case 0xB0 ... 0xB7: { int g = op & 7; u32 k = d->imm & 255; if (g < 4) { if (!(~kz[g] & 0xFFFFFF00u)) { vor_schreiben(g, 0, 0); li(RX(g), k); kz[g] = ~k; return 1; } li(t2, k); schreib(g, t2, 1, 1); } else { li(t2, k); schreib(g, t2, 1, 1); } return 1; }
    case 0xB8 ... 0xBF: { int g = op & 7; if (d->osz == 2) { li(t2, d->imm & 65535); schreib(g, t2, 2, 1); return 1; } vor_schreiben(g, 0, 0); if (g == SP) { li(t2, d->imm); add(ZSP, t2, s1); return 1; } li(RX(g), d->imm); kz[g] = ~d->imm; if (g == CX && d->imm - 1 < 16) cxk = (s32)d->imm; return 1; }
    case 0xC0: case 0xC1: P(); return schiebe(d, z, d->reg, 0, d->imm & 31, d->mem, d->rm, im, p);
    case 0xD0: case 0xD1: P(); return schiebe(d, z, d->reg, 0, 1, d->mem, d->rm, im, p);
    case 0xD2: case 0xD3: P(); return schiebe(d, z, d->reg, 1, 0, d->mem, d->rm, im, p);
    case 0xC2: case 0xC3: { if (d->osz == 2) return 0; daheim(FRET); lw(t2, ZSP, 0); u32 k = 4 + (op == 0xC2 ? d->imm : 0); 
#ifndef JIT_PRUEF
            if (!Z.top) { andi(t0, ZSP, 0x3FC); add(t0, t0, s0); lw(ra, t0, OFS(rk)); }
#endif
            if (k < 2048) addi(ZSP, ZSP, (int)k); else { li(t1, k); add(ZSP, ZSP, t1); }
#ifndef JIT_PRUEF
            if (!Z.top) { fpu_ordnen(); I(0, x0, ra, RK_WEG, 0x67); return 2; }
#endif
            ausgang_t2(n); return 2; }
    case 0xC6: case 0xC7: { u32 k = d->imm; if (d->mem) { P(); int r = x0; if (z == 1) k &= 255; if (k) { li(t2, k); r = t2; } ablage(r, p, im, z); } else { if (z == 4) { vor_schreiben(d->rm, 0, 0); if (d->rm == SP) return 0; li(RX(d->rm), k); kz[d->rm] = ~k; } else { li(t2, z == 1 ? k & 255 : k & 65535); schreib(d->rm, t2, z, 1); } } return 1; }
    case 0xC8: { if (d->imm & 31) return 0; vor_schreiben(BP, 0, 0); addi(ZSP, ZSP, -4); sw(RX(BP), ZSP, 0); sub(RX(BP), ZSP, s1); if (d->imm2 < 2048) addi(ZSP, ZSP, -(int)d->imm2); else { li(t1, d->imm2); sub(ZSP, ZSP, t1); } return 1; }
    case 0xC9: vor_schreiben(BP, 0, 0); add(ZSP, RX(BP), s1); lw(RX(BP), ZSP, 0); addi(ZSP, ZSP, 4); return 1;
    case 0xE3: { int r = RX(CX); if (d->a16) slli(r = t0, RX(CX), 16); seitwaerts(BEQ, r, x0, d->imm, n); return 1; }
    case 0xE2: { vor_schreiben(CX, -1, 1); addi(RX(CX), RX(CX), -1); seitwaerts(d->reg == UM ? BEQ : BNE, RX(CX), x0, d->imm, n); return 1; }
    case 0xE8:
        li(t1, nip); addi(ZSP, ZSP, -4); sw(t1, ZSP, 0);
#ifdef JIT_PRUEF
        ausgang(d->imm, n, 0); return 2;
#else
        daheim(leben(d->imm, 0)); fpu_ordnen(); rk_ablegen(); sprung(d->imm, ra); rk_rueckkehr(nip); return 2;
#endif
    case 0xE9: case 0xEB: ausgang_ende(d->imm, n); return 2;
    case 0xF5: f_cf(t3); xori(t3, t3, 1); if ((live & FO) && Z.lz.of != HOME) f_of(t4); if (Z.lz.zs == SUBF && live) f_res(t5), Z.lz.zs = HOME; Z.lz.cf = Z.lz.of = HOME; return 1;
    case 0xF8: case 0xF9: if (live & (FO | FZ | FS_ | FP)) alle_daheim(live & ~FC); if (live & FC) li(t3, op & 1); Z.lz.cf = HOME; return 1;
    case 0xF6: case 0xF7: switch (d->reg) {
        case 0: case 1: { if (!live) return 1; int sg = z == 4 ? 0 : live & (FS_ | FP) ? 1 : 0, a; if (d->mem) { P(); lade(t1, p, im, z, sg); a = t1; } else a = lies(d->rm, z, sg, t1); u32 k = z == 4 ? d->imm : z == 2 ? (sg ? (u32)(s32)(s16)d->imm : d->imm & 65535) : sg ? (u32)(s32)(s8)d->imm : d->imm & 255; int r = jetzt_naechster ? t2 : s10; if ((s32)k >= -2048 && (s32)k < 2048) andi(r, a, (int)k); else { li(t2, k); and(r, a, t2); } setz_res(r); return 1; }
        case 2: { if (d->mem) { P(); lade(t2, p, im, z, 0); xori(t2, t2, -1); ablage(t2, p, im, z); } else { xori(t2, lies(d->rm, z, 2, t2), -1); schreib(d->rm, t2, z, 0); } return 1; }
        case 3: { int fl = live; if (z != 4 && (fl & (FC | FO))) return 0; if (d->mem) { P(); lade(t1, p, im, z, 0); } else mv(t1, lies(d->rm, z, 0, t1)); sub(t2, x0, t1); if (fl & FC) snez(t3, t1); if (fl & FO) return 0; if (d->mem) ablage(t2, p, im, z); else { live = 0; schreib(d->rm, t2, z, 0); live = fl; } if (fl) { sext(s10, z == 4 && !d->mem ? gwert(d->rm, t2) : t2, z); Z.lz.zs = REGF; Z.lz.r = s10; Z.lz.cf = HOME; Z.lz.of = HOME; } return 1; }
        case 4: case 5: { if (z == 1 && !live) { int sg = d->reg == 5, b, a; if (d->mem) { P(); lade(t2, p, im, 1, sg); b = t2; } else b = lies(d->rm, 1, sg, t2); a = lies(AX, 1, sg, t1); mul(t2, a, b); schreib(AX, t2, 2, 0); return 1; } if (z != 4) return 0; int fl = live; live = 0; int b; if (d->mem) { P(); lade(t2, p, im, 4, 0); b = t2; } else b = lies(d->rm, 4, 0, t2); vor_schreiben(AX, 0, 0); vor_schreiben(DX, 0, 0); if (b == RX(DX) || b == RX(AX)) { mv(t2, b); b = t2; } if (d->reg == 4) mulhu(RX(DX), RX(AX), b); else mulh(RX(DX), RX(AX), b); mul(RX(AX), RX(AX), b); if (fl) { if (d->reg == 4) snez(t3, RX(DX)); else { srai(t0, RX(AX), 31); xor(t0, t0, RX(DX)); snez(t3, t0); } mv(t4, t3); mv(t5, RX(AX)); Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; } live = fl; return 1; }
        default: { if (z != 4) return 0; int b; if (d->mem) { P(); lade(t2, p, im, 4, 0); b = t2; } else b = lies(d->rm, 4, 0, t2); if (b != t2) { mv(t2, b); } b = t2; /* schneller Weg, wenn EDX nur die Fortsetzung von EAX ist */
            if (d->reg == 6) { daheim(live); if (live) Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; { int l = live; live = 0; vor_schreiben(AX, 0, 0); vor_schreiben(DX, 0, 0); live = l; } u32 *lang = bra(BNE, RX(DX), x0); R(1, 7, RX(DX), RX(AX), b, 0x33); divu(RX(AX), RX(AX), b); u32 *weiter = bra(BEQ, x0, x0); fix(lang); mv(a0, RX(AX)); mv(a1, RX(DX)); mv(a2, b); jal(t0, st_div); pool_leer(); mv(RX(AX), a0); mv(RX(DX), a1); fix(weiter); return 1; }
            daheim(live); if (live) Z.lz.zs = Z.lz.cf = Z.lz.of = HOME; { int l = live; live = 0; vor_schreiben(AX, 0, 0); vor_schreiben(DX, 0, 0); live = l; }
            srai(t0, RX(AX), 31); u32 *lang = bra(BNE, t0, RX(DX)); rems(RX(DX), RX(AX), b); divs(RX(AX), RX(AX), b); u32 *weiter = bra(BEQ, x0, x0); fix(lang); mv(a0, RX(AX)); mv(a1, RX(DX)); mv(a2, b); jal(t0, st_idiv); pool_leer(); mv(RX(AX), a0); mv(RX(DX), a1); fix(weiter); return 1; } }
        return 0;
    case 0xFE: case 0xFF: switch (d->reg) {
        case 0: case 1: P(); incdec(d, z, d->reg, d->mem, d->rm, im, p); return 1;
        case 2: case 4: { if (op == 0xFE) return 0;
#ifndef JIT_PRUEF
            if (d->reg == 4 && !Z.top && d->mem && d->disp - D(TAFEL_AB) < TAFEL_BIS - TAFEL_AB && d->base < 0 && d->idx >= 0 && d->idx != SP && d->sc == 2 && d->seg != 1 && d->seg < 5 && !(~kz[d->idx] & ~255u)) { int ta = tafel_zu(d->disp);
                if (ta >= 0) { daheim(0); fpu_ordnen(); zaehl(n); u32 T = (u32)tafel[ta], hi = (T + 0x800) & 0xfffff000u; int lo = (int)(T - hi); slli(t0, RX(d->idx), 2); w(hi | (u32)t1 << 7 | 0x37); add(t0, t0, t1);
                    lw(a0, t0, lo); u32 *f = bra(BEQ, a0, x0); jr(a0); fix(f); addi(t0, t0, lo); sw(t0, s0, OFS(nach)); P(); lade(t2, p, im, 4, 0); li(t1, 0); jal(x0, st_out); return 2; } }      /* t1 = TOP */
#endif
            if (d->mem) { P(); lade(t2, p, im, 4, 0); } else mv(t2, gwert(d->rm, t2)); if (d->reg == 2) { li(t1, nip); addi(ZSP, ZSP, -4); sw(t1, ZSP, 0);
#ifndef JIT_PRUEF
                if (!Z.top) { daheim(0); fpu_ordnen(); rk_ablegen(); w(jenc(ra, weg(cp, st_disp_nah()))); rk_rueckkehr(nip); return 2; }
#endif
            }
#ifndef JIT_PRUEF
            else if (!Z.top) { /* Verteiler gleich hier: Die CPU sagt das Ziel dann je Stelle vorher */
                daheim(0); fpu_ordnen(); zaehl(n);
                li(t0, LO); sub(t0, t2, t0); li(t1, N_IP); u32 *f1 = bra(BGEU, t0, t1); slli(t0, t0, 2); u32 T = (u32)tbl, hi = (T + 0x800) & 0xfffff000u; w(hi | (u32)t1 << 7 | 0x37); add(t0, t0, t1); lw(a0, t0, (int)(T - hi)); u32 *f2 = bra(BEQ, a0, x0); jr(a0);
                fix(f1); fix(f2); jal(x0, st_disp_nah()); return 2; }
#endif
            ausgang_t2(n); return 2; }
        case 6: { if (d->osz == 2) return 0; int v = t2; if (d->mem) { P(); lade(t2, p, im, 4, 0); } else v = gwert(d->rm, t2); addi(ZSP, ZSP, -4); sw(v, ZSP, 0); return 1; } }
        return 0; }
    return 0; }

static s32 sprungweite(u32 i){ if ((i & 127) == 0x63) return (s32)(((s32)i >> 31 << 12) | (s32)((i >> 7 & 1) << 11 | (i >> 25 & 63) << 5 | (i >> 8 & 15) << 1)); return (s32)(((s32)i >> 31 << 20) | (s32)((i >> 12 & 255) << 12 | (i >> 20 & 1) << 11 | (i >> 21 & 1023) << 1)); }
#define N_KURZ 12288
/* --- Umordnen: Die CPU wartet, wenn ein Befehl sein Ergebnis zu frueh braucht (Laden 2 Takte, Gleitkomma 3 bis 6). Zwischen zwei
 * Spruengen oder Sprungzielen werden unabhaengige Befehle darum vorgezogen. Reihenfolge von Ablegen und Laden bleibt, ausser beide
 * benutzen denselben Zeiger mit getrennten Versaetzen */
typedef struct { u8 q1, q2, z, lat, mem, zr; s16 von, bis; } Bf;           /* Registernummern: 0 keins, 1-31 ganz, 32-63 Gleitkomma */
static int zerlege_rv(u32 i, Bf *b){                    /* 0 = Grenze */
    u32 op = i & 127, d = i >> 7 & 31, f3 = i >> 12 & 7, s = i >> 15 & 31, q = i >> 20 & 31; b->mem = b->lat = b->q2 = 0; b->q1 = (u8)s; b->z = (u8)d;
    switch (op) {
    case 0x37: b->q1 = 0; return 1;
    case 0x13: return 1;
    case 0x33: b->q2 = (u8)q; if (i >> 25 == 1) b->lat = 2; return 1;
    case 0x07: b->z = (u8)(32 + d); /* fallthrough */
    case 0x03: b->lat = 2; b->mem = 1; b->zr = (u8)s; b->von = (s16)((s32)i >> 20); b->bis = (s16)(b->von + (1 << (f3 & 3))); return 1;
    case 0x23: case 0x27: b->q2 = (u8)(op == 0x27 ? 32 + q : q); b->z = 0; b->mem = 2; b->zr = (u8)s; b->von = (s16)(((s32)i >> 25 << 5) | (s32)d); b->bis = (s16)(b->von + (1 << (f3 & 3))); return 1;
    case 0x53: { u32 f7 = i >> 25; b->q1 = (u8)(32 + s); b->q2 = (u8)(32 + q); b->z = (u8)(32 + d); b->lat = 6;
        if (f7 == 8) b->lat = 4; else if (f7 == 0x10 || f7 == 0x14) b->lat = 2; else if (f7 == 0x2c || f7 == 0x0c) { b->lat = 1; if (f7 == 0x2c) b->q2 = 0; } else if (f7 == 0x50) { b->z = (u8)d; b->lat = 1; } else if (f7 == 0x60 || f7 == 0x70) { b->q2 = 0; b->z = (u8)d; b->lat = 2; } else if (f7 == 0x68 || f7 == 0x78) { b->q1 = (u8)s; b->q2 = 0; b->lat = 2; } return 1; } }
    return 0; }
#define FENSTER 12
static void ordne(u32 *a, const Bf *b, int n){          /* hoechstens 32 Befehle; gewaehlt wird unter den naechsten FENSTER offenen */
    static u32 vor[32], neu[32], liest[64]; static s8 letzter[64]; static u8 hoch[32], da[64], q1[32], q2[32], ms[32], lst[33]; int nm = 0;      /* letzter: Nummer + 1 */
    for (int i = 0; i < n; i++) { const Bf *y = &b[i]; u32 bit = 1u << i, v = 0; int r = y->z, u = y->q1, w_ = y->q2; q1[i] = (u8)letzter[u]; q2[i] = (u8)letzter[w_]; hoch[i] = 0;
        if (q1[i]) v |= 1u << (q1[i] - 1); if (q2[i]) v |= 1u << (q2[i] - 1);
        if (y->mem) { for (int k = 0; k < nm; k++) { int j = ms[k]; const Bf *x = &b[j]; if ((x->mem | y->mem) & 2 && (x->zr != y->zr || letzter[x->zr] > j + 1 || (x->bis > y->von && y->bis > x->von))) v |= 1u << j; } ms[nm++] = (u8)i; }
        if (r) { v |= liest[r]; if (letzter[r]) v |= 1u << (letzter[r] - 1); } if (u) liest[u] |= bit; if (w_) liest[w_] |= bit; if (r) { letzter[r] = (s8)(i + 1); liest[r] = 0; } vor[i] = v & ~bit; }
    for (int i = n - 1; i > 0; i--) { int j = q1[i] - 1; if (j >= 0) { int h = hoch[i] + 1 + b[j].lat; if (h > hoch[j]) hoch[j] = (u8)h; } j = q2[i] - 1; if (j >= 0) { int h = hoch[i] + 1 + b[j].lat; if (h > hoch[j]) hoch[j] = (u8)h; } }
    for (int i = 0; i < n; i++) { const Bf *y = &b[i]; liest[y->q1] = liest[y->q2] = 0; letzter[y->z] = 0; liest[y->z] = 0; da[y->q1] = da[y->q2] = da[y->z] = 0; lst[i] = (u8)i; }
    u32 offen_ = n == 32 ? ~0u : (1u << n) - 1; int takt = 0, rest = n;
    for (int k = 0; k < n; k++) { int best = -1, bz = 0, bs = 0, bh = 0, f = rest < FENSTER ? rest : FENSTER; for (int s = 0; s < f; s++) { int i = lst[s]; if (vor[i] & offen_) continue; int z = da[b[i].q1], z2 = da[b[i].q2]; if (z2 > z) z = z2; if (z < takt) z = takt; if (best < 0 || z < bz || (z == bz && hoch[i] > bh)) { best = i; bz = z; bs = s; bh = hoch[i]; } }
        offen_ &= ~(1u << best); neu[k] = a[best]; takt = bz + 1; if (b[best].z) da[b[best].z] = (u8)(takt + b[best].lat); rest--; for (int s = bs; s < rest; s++) lst[s] = lst[s + 1]; }
    for (int i = 0; i < n; i++) a[i] = neu[i]; }
/* --- Doppeltes streichen: Jeder Wert im fertigen Code bekommt eine Nummer. Was ein Befehl ausrechnet oder laedt, obwohl es schon in seinem Zielregister steht,
 * faellt weg (LUECKE, kuerzen() laesst sie aus); ein geladener Wert, den ein anderes Register noch hat, wird von dort umkopiert. Das gilt ueber Seitenausstiege
 * hinweg geradeaus weiter; an jeder angesprungenen Stelle und hinter jedem Ruf faengt es von vorn an. Eine Ablage vergisst alles Geladene, ausser neben ihr am
 * selben Zeiger */
#define LUECKE 0x13u
#define N_WERT 64
static struct { u32 art, a, b, nr, zeit; } wert[N_WERT]; static struct { u32 z, nr; s16 von; u8 f3; } mem_w[16]; static u32 wn_nr, wn_zeit, wn_r[32], wn_c[32], wn_fest; static int wn_m;      /* wn_fest: Register, deren Zahl (wn_c) bekannt ist */
static u32 wert_nr(u32 art, u32 a, u32 b){ u32 i = ((art * 0x9E3779B1u ^ a) * 0x85EBCA6Bu + b * 0xC2B2AE35u) >> 26; if (wert[i].zeit != wn_zeit || wert[i].art != art || wert[i].a != a || wert[i].b != b) { wert[i].zeit = wn_zeit; wert[i].art = art; wert[i].a = a; wert[i].b = b; wert[i].nr = ++wn_nr; } return wert[i].nr; }
static void wert_leer(void){ wn_zeit++; wn_m = 0; u32 nr = wn_nr; for (int i = 1; i < 32; i++) wn_r[i] = ++nr; wn_nr = nr; wn_r[0] = wert_nr(0x37, 0, 0); wn_c[0] = 0; wn_fest = 1; }
static void saeubern(u32 *a, u32 *e){
    int im = 0, n = (int)(e - a); static u8 ziel[N_KURZ + 1]; if (n > N_KURZ || n_marke >= 1024) return; memset(ziel, 0, (size_t)n + 1); wert_leer();
    for (; im < n_marke; im++) if (marke[im] >= a && marke[im] <= e) ziel[marke[im] - a] = 1;
    for (int i = 0; i < n; i++) { u32 op = a[i] & 127; if (op == 0x63 || op == 0x6F) { s32 z = i + sprungweite(a[i]) / 4; if (z >= 0 && z <= n) ziel[z] = 1; } }
    for (int i = 0; i < n; i++) { u32 w_ = a[i], op = w_ & 127, d = w_ >> 7 & 31, f3 = w_ >> 12 & 7, s = w_ >> 15 & 31, q = w_ >> 20 & 31, nr, v; if (ziel[i]) wert_leer();
        switch (op) {
        case 0x63: break;
        case 0x37: v = w_ & 0xfffff000u; if (!d) break;
            if (i + 1 < n && !ziel[i + 1] && (a[i + 1] & 0xFFFFF) == (d << 15 | d << 7 | 0x13)) { u32 g = v + (u32)((s32)a[i + 1] >> 20); if (wn_fest >> d & 1 && wn_c[d] == g) { a[i] = a[i + 1] = LUECKE; i++; break; } }
            if (wn_fest >> d & 1 && wn_c[d] == v) { a[i] = LUECKE; break; } wn_fest |= 1u << d; wn_c[d] = v; wn_r[d] = wert_nr(0x37, v, 0); break;
        case 0x13: case 0x33: { if (!d) break; int fest = 0; if (op == 0x13 && !f3) { s32 k = (s32)w_ >> 20; v = wn_c[s] + (u32)k; fest = wn_fest >> s & 1; nr = !k ? wn_r[s] : fest ? wert_nr(0x37, v, 0) : wert_nr(w_ & 0xFFF0707Fu, wn_r[s], 0); }
            else nr = op == 0x13 ? wert_nr(w_ & 0xFFF0707Fu, wn_r[s], 0) : wert_nr(w_ & 0xFE00707Fu, wn_r[s], wn_r[q]);
            if (nr == wn_r[d]) { a[i] = LUECKE; break; } wn_r[d] = nr; if (fest) wn_fest |= 1u << d, wn_c[d] = v; else wn_fest &= ~(1u << d); break; }
        case 0x03: { s32 von = (s32)w_ >> 20; int k = 0; if (!d) break; while (k < wn_m && !(mem_w[k].von == von && mem_w[k].z == wn_r[s] && mem_w[k].f3 == f3)) k++;
            if (k < wn_m) { nr = mem_w[k].nr; if (nr == wn_r[d]) { a[i] = LUECKE; break; } for (u32 g = 1; g < 32; g++) if (wn_r[g] == nr) { a[i] = g << 15 | d << 7 | 0x13; break; } wn_r[d] = nr; wn_fest &= ~(1u << d); break; }
            if (wn_m == 16) k = (int)(wn_nr & 15); else wn_m++; mem_w[k].z = wn_r[s]; mem_w[k].von = (s16)von; mem_w[k].f3 = (u8)f3; mem_w[k].nr = wn_r[d] = ++wn_nr; wn_fest &= ~(1u << d); break; }
        case 0x23: case 0x27: { s32 von = ((s32)w_ >> 25 << 5) | (s32)d, bis = von + (1 << f3); int m = 0; for (int k = 0; k < wn_m; k++) if (mem_w[k].z == wn_r[s] && (mem_w[k].von >= bis || von >= mem_w[k].von + (1 << (mem_w[k].f3 & 3)))) { if (k != m) mem_w[m] = mem_w[k]; m++; }
            wn_m = m; if (op == 0x23 && f3 == 2) { int k = wn_m == 16 ? 0 : wn_m++; mem_w[k].z = wn_r[s]; mem_w[k].von = (s16)von; mem_w[k].f3 = 2; mem_w[k].nr = wn_r[q]; } break; }
        case 0x07: break;
        case 0x53: { u32 f7 = w_ >> 25; if ((f7 == 0x50 || f7 == 0x60 || f7 == 0x70) && d) wn_r[d] = ++wn_nr, wn_fest &= ~(1u << d); break; }
        default: wert_leer(); } } }
/* Stueck fuer Stueck; Stuecke, in denen nichts wartet, bleiben wie sie sind. */
static void ordnen(u32 *a, u32 *e){ static Bf b[32]; if (n_marke >= 1024) return; int im = 0; for (u32 *p = a; p < e; ) { while (im < n_marke && marke[im] <= p) im++; u32 *g = im < n_marke && marke[im] < e ? marke[im] : e; int n = 0, wartet = 0;
        for (; n < 32 && p + n < g && zerlege_rv(p[n], &b[n]); n++) for (int d = 1; d <= 3 && d <= n; d++) { const Bf *x = &b[n - d]; if (x->z && x->lat >= d && (x->z == b[n].q1 || x->z == b[n].q2)) wartet = 1; }
        if (wartet && n > 2) ordne(p, b, n); p += n ? n : 1; } }
/* Rueckwaerts ueber den Block: vorher[] = Teile, die vor Befehl d noch gebraucht werden. Unbekanntes und Spruenge brauchen alles */
#define TL(g, z) do { int g_ = (g); if ((z) == 4) v[g_] |= 7; else if ((z) == 2) v[g_] |= 3; else v[g_ & 3] |= g_ & 4 ? 2 : 1; } while (0)
#define TS(g, z) do { int g_ = (g); if ((z) == 4) v[g_] = 0; else if ((z) == 2) v[g_] &= 4; else v[g_ & 3] &= g_ & 4 ? 5 : 6; } while (0)
static int weitsicht;                                  /* Bloecke mit Byte-Strecken: auch hinter Spruenge sehen */
static void teile_ab(u32 ip, u8 *v);
static void teile(const In *d, u8 *v){
    int op = d->op, z = op & 1 ? d->osz : 1;
    if (d->esc && (op & 0xF8) == 0xC8 && d->osz == 4) { if (v[op & 7]) v[op & 7] = 7; return; }
    if (weitsicht && (d->esc ? (op & 0xF0) == 0x80 : op >> 4 == 7)) { u8 w_[8]; teile_ab(d->imm, w_); for (int i = 0; i < 8; i++) v[i] |= w_[i]; return; }
    if (weitsicht && !d->esc && (op == 0xE9 || op == 0xEB)) { teile_ab(d->imm, v); return; }
    if (weitsicht && !d->esc && (op == 0xE2 || op == 0xE3)) { u8 w_[8]; teile_ab(d->imm, w_); for (int i = 0; i < 8; i++) v[i] |= w_[i]; v[CX] = 7; return; }
    if (d->esc) { if (op == 0xB6 || op == 0xB7 || op == 0xBE || op == 0xBF) { TS(d->reg, d->osz); if (!d->mem) TL(d->rm, op & 1 ? 2 : 1); goto adr; } if (op == 0xAF) { TL(d->reg, z); if (!d->mem) TL(d->rm, z); goto adr; } if ((op & 0xF0) == 0x90) { if (!d->mem) TS(d->rm, 1); goto adr; } goto alles; }
    if (op < 0x40 && (op & 7) < 6 && op >> 3 != 2 && op >> 3 != 3) { int f = op & 7, o = op >> 3; if (f > 3) { if (o == 4 && z == 4) v[AX] = (u8)((d->imm & 0xFF ? 1 : 0) | (d->imm & 0xFF00 ? 2 : 0) | (d->imm >> 16 ? 4 : 0)); else TL(AX, z); return; } int zi = f < 2 ? d->rm : d->reg, q = f < 2 ? d->reg : d->rm; if (o == 6 && !d->mem && zi == q) { TS(zi, z); return; } TL(d->reg, z); if (!d->mem) TL(d->rm, z); goto adr; }
    switch (op) {
    case 0x40 ... 0x4F: TL(op & 7, 4); return;
    case 0x50 ... 0x57: TL(op & 7, 4); TL(SP, 4); return;
    case 0x58 ... 0x5F: if (d->osz == 2) goto alles; TS(op & 7, 4); TL(SP, 4); return;
    case 0x80: case 0x81: case 0x83: if (d->reg == 2 || d->reg == 3) goto alles; if (d->reg == 4 && !d->mem && z == 4) { v[d->rm] = (u8)((d->imm & 0xFF ? 1 : 0) | (d->imm & 0xFF00 ? 2 : 0) | (d->imm >> 16 ? 4 : 0)); return; } if (!d->mem) TL(d->rm, z); goto adr;
    case 0x84: case 0x85: TL(d->reg, z); if (!d->mem) TL(d->rm, z); goto adr;
    case 0x88: case 0x89: if (!d->mem) TS(d->rm, z); TL(d->reg, z); goto adr;
    case 0x8A: case 0x8B: TS(d->reg, z); if (!d->mem) TL(d->rm, z); goto adr;
    case 0x8D: if (d->osz == 2) goto alles; TS(d->reg, 4); goto adr;
    case 0x90: return;
    case 0x61: if (d->osz == 2) goto alles; memset(v, 0, 8); v[SP] = 7; return;
    case 0x69: case 0x6B: TS(d->reg, z); if (!d->mem) TL(d->rm, z); goto adr;
    case 0x98: if (d->osz == 2) goto alles; TS(AX, 4); TL(AX, 2); return;
    case 0xAC: case 0xAD: if (d->rep) goto alles; TS(AX, z); TL(SI, 4); return;
    case 0xD0: case 0xD1: case 0xD2: case 0xD3: if (op & 2) TL(CX, 1); if (!d->mem) TL(d->rm, z); goto adr;
    case 0xFE: case 0xFF: if (d->reg > 1) goto alles; if (!d->mem) TL(d->rm, z); goto adr;
    case 0x99: if (d->osz == 2) goto alles; TS(DX, 4); TL(AX, 4); return;
    case 0xA0: case 0xA1: TS(AX, z); goto adr;
    case 0xA2: case 0xA3: TL(AX, z); goto adr;
    case 0xA8: case 0xA9: TL(AX, z); return;
    case 0xB0 ... 0xB7: TS(op & 7, 1); return;
    case 0xB8 ... 0xBF: TS(op & 7, d->osz); return;
    case 0xC0: case 0xC1: if (d->reg != 4 && d->reg != 5 && d->reg != 7) goto alles; if (d->mem) goto adr;
        if (op == 0xC1 && z == 4 && d->reg == 4 && ((d->imm & 31) > 16 || ((d->imm & 31) == 16 && !(leben(d->ip + d->len, 0) & FC)))) { /* bei 16 kommt CF aus Bit 16 */ TS(d->rm, 4); TL(d->rm, 2); } else TL(d->rm, z); return;
    case 0xC6: case 0xC7: if (!d->mem) TS(d->rm, z); goto adr;
    case 0xF6: if (d->reg == 4 || d->reg == 5) { v[AX] &= 4; v[AX] |= 1; if (!d->mem) TL(d->rm, 1); goto adr; } goto alles;
    default: goto alles; }
adr: if (d->mem) { if (d->base >= 0) v[d->base] |= 7; if (d->idx >= 0) v[d->idx] |= 7; } return;
alles: memset(v, 7, 8); }
/* Was ab ip noch gebraucht wird. Datenfluss ueber die naechsten LA_N Befehle, auch durch Schleifen und beide Wege von Spruengen; was dahinter liegt, nach
 * Ruecksprung, Aufruf oder berechnetem Sprung kommt, braucht alles. -DGIFT prueft es: An jedem Blockausgang wird Muell in die angeblich toten Teile geschrieben */
#define LA_N 32
static void teile_ab(u32 ip, u8 *v){
    static struct { u32 ip; u8 v[8]; } m[1024]; u32 h = (ip ^ ip >> 10) & 1023; if (m[h].ip == ip) { memcpy(v, m[h].v, 8); return; }
    static In b[LA_N]; static u8 in[LA_N][8]; static s8 f[LA_N], j[LA_N]; int n = 1, da = 0, vor = weitsicht; b[0].ip = ip;      /* f, j: Nummer des Nachfolgers dahinter und am Sprungziel, -1 keiner, -2 unbekannt */
    for (; da < n; da++) { In *d = &b[da]; u32 a = d->ip, w_[2] = { 0, 0 }; memset(in[da], 0, 8); f[da] = j[da] = -1; if (a - LO >= N_IP - 16) { d->len = 0; f[da] = -2; continue; } while (gm[a] == 0x90 && a - LO < N_IP - 16) a++; dec(d, a); int o = d->op;
        if (d->esc ? o == 0x0B || o == 0x0F : o == 0xC2 || o == 0xC3 || o == 0xE8 || (o >= 0xCA && o <= 0xCF) || o == 0x9A || o == 0xEA || o == 0xF4 || o == 0xE0 || o == 0xE1 || (o == 0xFF && d->reg > 1 && d->reg < 6)) { d->len = 0; f[da] = -2; continue; }
        if (d->esc ? (o & 0xF0) == 0x80 : o >> 4 == 7 || o == 0xE2 || o == 0xE3) w_[0] = a + d->len, w_[1] = d->imm; else if (!d->esc && (o == 0xE9 || o == 0xEB)) w_[1] = d->imm; else w_[0] = a + d->len;
        for (int k = 0; k < 2; k++) if (w_[k]) { int x = 0; while (x < n && b[x].ip != w_[k]) x++; if (x == n) { if (n < LA_N) b[n++].ip = w_[k]; else x = -2; } *(k ? &j[da] : &f[da]) = (s8)x; } }
    weitsicht = 0; for (int neu = 1; neu; ) { neu = 0; for (int i = n - 1; i >= 0; i--) { const In *d = &b[i]; u8 w_[8] = { 0 }; for (int k = 0; k < 2; k++) { int x = k ? j[i] : f[i]; for (int g = 0; g < 8; g++) w_[g] |= x == -2 ? 7 : x >= 0 ? in[x][g] : 0; }
        if (d->len && j[i] == -1) teile(d, w_); else if (d->len && !d->esc && (d->op == 0xE2 || d->op == 0xE3)) w_[CX] = 7;
        if (memcmp(w_, in[i], 8)) memcpy(in[i], w_, 8), neu = 1; } }
    weitsicht = vor; m[h].ip = ip; memcpy(m[h].v, in[0], 8); memcpy(v, in[0], 8); }
#ifdef GIFT
static void vergifte(u32 ip){ u8 v[8]; teile_ab(ip, v); for (int g = 0; g < 8; g++) if (g != SP) { u32 m = (v[g] & 1 ? 0 : 0xA5u) | (v[g] & 2 ? 0 : 0xA500u) | (v[g] & 4 ? 0 : 0xA5A50000u); if (m) { li(t0, m); xor(RX(g), RX(g), t0); } } }
#endif

/* --- Byte-Strecken -------------------------------------------------------------------------------------------------
 * Folgen von Lade-, Ablege- und Tauschbefehlen auf EAX..EBX, oft an krummen Adressen. Hier wird je Byte gemerkt, wo es steckt: in einem
 * eigenen Register, in einem noch unberuehrten Gastregister oder nirgends (null). Umdrehen und Tauschen ist dann nur Umbenennen, und
 * was gleich wieder abgelegt wird, muss nie zum Wort zusammengesetzt werden. Am Ende entstehen die Woerter, die noch jemand liest. */
#define QG(g, k) ((u8)(64 + (g) * 4 + (k)))            /* Byte k im Gastregister g */
#define QNULL 32
static u8 qb[4][4], qneu[4];                           /* 0 = gleichgueltig, 1-31 = Register, QNULL, QG */
static u32 genommen;
static int q_voll(int g){ for (int k = 0; k < 4; k++) if (qb[g][k] != QG(g, k)) return 0; return 1; }
static int q_belegt(int r){ for (int g = 0; g < 4; g++) for (int k = 0; k < 4; k++) if (qb[g][k] == r) return 1; return 0; }
static int q_gast(int g, int ausser){ for (int h = 0; h < 4; h++) if (h != ausser) for (int k = 0; k < 4; k++) if (qb[h][k] >> 2 == 16 + g) return 1; return 0; }
static int q_frei(void){                                /* Register fuer ein Byte; zwei Plaetze bleiben fuer Zeiger */
    int f = 0, m = -1; for (int i = 0; i < 7; i++) { if (pool[i].art == 3 && !q_belegt(PR[i]) && !(genommen >> PR[i] & 1)) pool[i].art = 0; if (pool[i].art != 3) { f++; if (m < 0 || (pool[m].art && (!pool[i].art || pool[i].zeit < pool[m].zeit))) m = i; } }
    for (int g = 0; g < 4; g++) if (!q_gast(g, -1) && !q_belegt(RX(g)) && !(genommen >> RX(g) & 1)) { genommen |= 1u << RX(g); return RX(g); }
    for (int r = s10; r <= s11; r++) if (!q_belegt(r) && !(genommen >> r & 1)) { genommen |= 1u << r; return r; }      /* spaete Flags gibt es in einer Strecke nicht */
    if (f < 3) return 0; pool[m].art = 3; genommen |= 1u << PR[m]; return PR[m]; }
static void q_anders(int g){ kz[g] = 0; if (g == CX) cxk = -1; for (int i = 0; i < 7; i++) if (pool[i].art == 1 && pool[i].g == g) pool[i].art = 0; }
static int q_hol(int q, int t, int sauber){             /* Byte in ein Register; sauber: obere Bits null */
    if (q == QNULL || !q) return x0; if (q < 32) return q; int r = RX((q - 64) >> 2), k = q & 3; if (!k) { if (!sauber) return r; andi(t, r, 255); return t; } srli(t, r, 8 * k); if (sauber && k < 3) andi(t, t, 255); return t; }
static struct { u8 q[4], l; int r; } fertig_q[4]; static int n_fq;      /* schon gebaute Woerter: gleiche Haelften kommen von dort */
static int halb_da(const u8 *q, int l, int k, int *reg){ if ((l >> (k - 1) & 3) != 3 || !q[k - 1]) return 0; for (int i = 0; i < n_fq; i++) for (int j = 1; j < 4; j += 2) if ((fertig_q[i].l >> (j - 1) & 3) == 3 && fertig_q[i].q[j] == q[k] && fertig_q[i].q[j - 1] == q[k - 1]) { *reg = fertig_q[i].r; return j; } return 0; }
static void q_bau(int z, const u8 *q, int l){           /* Wort aus den lebenden Bytes l nach z; benutzt t0 */
    int da = 0;
    for (int k = 3; k >= 0; k--) { if (!(l >> k & 1) || q[k] == QNULL || !q[k]) continue;
        if ((k & 1) && !(q[k] >= 64 && (q[k] & 1) && q[k - 1] == q[k] - 1)) { int r, j = halb_da(q, l, k, &r); if (j) { int y = da ? t0 : z;
            if (j == k) { if (k == 3) { srli(y, r, 16); slli(y, y, 16); } else { slli(y, r, 16); srli(y, y, 16); } } else if (k == 3) slli(y, r, 16); else srli(y, r, 16); if (da) or(z, z, t0); da = 1; k--; continue; } }
        if ((k & 1) && q[k] >= 64 && (q[k] & 3) == k && (!(l >> (k - 1) & 1) || q[k - 1] == q[k] - 1)) {      /* ganze Haelfte steht schon am Platz */
            int r = RX((q[k] - 64) >> 2), y = da ? t0 : z; if (k == 3) { srli(y, r, 16); slli(y, y, 16); } else { slli(y, r, 16); srli(y, y, 16); } if (da) or(z, z, t0); da = 1; k--; continue; }
        if ((k & 1) && l >> (k - 1) & 1 && q[k] >= 64 && (q[k] & 1) && q[k - 1] == q[k] - 1) {      /* ganze Haelfte zieht in die andere um */
            int r = RX((q[k] - 64) >> 2), y = da ? t0 : z; if (k == 3) slli(y, r, 16); else srli(y, r, 16); if (da) or(z, z, t0); da = 1; k--; continue; }
        int b = q_hol(q[k], t0, 1); if (!da) { if (k) slli(z, b, 8 * k); else mv(z, b); da = 1; } else { if (k) { slli(t0, b, 8 * k); b = t0; } or(z, z, b); } }
    if (!da) mv(z, x0); }
static void q_ende(const u8 *l){                        /* Gastregister wiederherstellen; l: lebende Bytes */
    static const u8 T[4] = { a0, a1, t1, t2 }; int ziel[4], nt = 0; n_fq = 0;
    for (int g = 0; g < 4; g++) { ziel[g] = -1; int fehlt = 0; for (int k = 0; k < 4; k++) { if (!(l[g] >> k & 1)) qb[g][k] = 0; else if (qb[g][k] != QG(g, k)) fehlt = 1; } if (fehlt) ziel[g] = -2; }
    u32 leer_[4]; for (int g = 0; g < 4; g++) { leer_[g] = 0; if (ziel[g] == -2) for (int k = 0; k < 4; k++) if (l[g] >> k & 1 && qb[g][k] == QNULL) leer_[g] |= 0xFFu << 8 * k; }
    for (int runde = 0; runde < 2; runde++) for (int g = 0; g < 4; g++) if (ziel[g] == -2) {
        int frei = 1, selbst = 0, solo = qb[g][0] == RX(g); for (int k = 1; k < 4; k++) if (qb[g][k] && qb[g][k] != QNULL) solo = 0;      /* steht schon richtig, der Rest ist leer */
        for (int h = 0; h < 4; h++) if (ziel[h] != -1 && ziel[h] < 32) for (int k = 0; k < 4; k++) if ((ziel[h] == -2) && !(solo && h == g && !k) && (qb[h][k] == RX(g) || qb[h][k] >> 2 == 16 + g)) { if (h == g) selbst = 1; else frei = 0; }
        int r = frei ? RX(g) : T[nt]; if (!frei && !runde) continue; if (frei && selbst) { q_bau(t2, qb[g], l[g]); bringe(RX(g), t2); } else q_bau(r, qb[g], l[g]); ziel[g] = frei ? -1 : r; if (!frei) nt++;      /* braucht nur es selbst noch das alte: Der letzte Befehl schreibt gleich ans Ziel */
        for (int i = 0; i < n_fq; i++) if (fertig_q[i].r == r) fertig_q[i--] = fertig_q[--n_fq]; memcpy(fertig_q[n_fq].q, qb[g], 4); fertig_q[n_fq].l = l[g]; fertig_q[n_fq++].r = r; }
    for (int g = 0; g < 4; g++) if (ziel[g] >= 0) mv(RX(g), ziel[g]);
    for (int g = 0; g < 4; g++) if (leer_[g]) kz[g] = leer_[g];
#ifdef GIFT                                            /* Pruefbau: Was angeblich niemand mehr liest, wird Muell */
    for (int g = 0; g < 4; g++) { u32 m = 0; for (int k = 0; k < 4; k++) if (!(l[g] >> k & 1)) m |= 0xA5u << (8 * k); if (m) { li(t0, m); xor(RX(g), RX(g), t0); q_anders(g); } }
#endif
    for (int i = 0; i < 7; i++) if (pool[i].art == 3) pool[i].art = 0; }
static int schiefe(const In *d){
    int s = 0; if (d->mem && d->base < 0 && d->idx < 0 && d->seg != 1 && d->seg < 5) s = d->disp & 1 ? 3 : d->disp & 2 ? 2 : 0; else if (BIT(b_schief, d->ip)) s = BIT(b_gerade, d->ip) ? 2 : 1;
    else if (d->mem && !d->esc && (d->op == 0x8B || d->op == 0x89) && d->ip - ENTP_AB < ENTP_BIS - ENTP_AB && (d->base == SI || d->base == DI || d->idx == SI || d->idx == DI)) s = 1;
    if (s == 2 && (d->esc ? op2(d) : (d->op & 1) && d->osz == 2)) s = 0;                /* 2-Byte-Zugriff auf gerader Adresse */
    return s; }
enum { Q_NEIN, Q_LADE, Q_ABLAGE, Q_KOPIE, Q_TAUSCH, Q_DREH, Q_SCHIEB, Q_UND, Q_NULL, Q_SONST };
/* and r32, Konstante aus ganzen Bytes 00 und FF */
static int bytemaske(const In *d){ if (d->esc || d->mem || d->osz != 4 || !(d->op == 0x25 || ((d->op == 0x81 || d->op == 0x83) && d->reg == 4 && d->rm < 4))) return 0; int m = 0; for (int k = 0; k < 4; k++) { u32 b = d->imm >> 8 * k & 255; if (b == 255) m |= 1 << k; else if (b) return 0; } return m; }
static int q_art(const In *d, int flags){
    int op = d->op, z = op & 1 ? d->osz : 1, g8 = z == 1; if (d->rep) return Q_NEIN; if (BIT(b_stelle, d->ip)) return !flags && op == 0x03 && d->mem && d->base < 0 && d->idx < 0 && d->osz == 4 && d->reg > SP ? Q_SONST : Q_NEIN;
    if (d->esc) return (op & 0xFC) == 0xC8 && d->osz == 4 ? Q_DREH : Q_NEIN;
    switch (op) {
    case 0x8A: case 0x8B: case 0x88: case 0x89: if (d->mem) { if (g8 || d->reg < 4) return op & 2 ? Q_LADE : Q_ABLAGE; return schiefe(d) ? Q_NEIN : Q_SONST; }
        if (g8 || (d->reg < 4 && d->rm < 4)) return Q_KOPIE; return d->osz == 4 && d->reg != SP && d->rm != SP ? Q_SONST : Q_NEIN;
    case 0x86: case 0x87: return !d->mem && (g8 || (d->reg < 4 && d->rm < 4)) ? Q_TAUSCH : Q_NEIN;
    case 0xC1: if (d->mem || flags || d->rm > 3 || (d->imm & 7) || !(d->imm & 31)) return Q_NEIN; if (d->osz == 2) return d->reg < 2 && (d->imm & 31) == 8 ? Q_SCHIEB : Q_NEIN; return d->reg < 2 || d->reg == 4 || d->reg == 5 ? Q_SCHIEB : Q_NEIN;
    case 0x90: return Q_SONST;
    case 0x31: case 0x33: return !flags && !d->mem && d->osz == 4 && d->reg == d->rm && d->rm < 4 ? Q_NULL : Q_NEIN;
    case 0x25: return !flags && bytemaske(d) ? Q_UND : Q_NEIN;
    case 0xB8 ... 0xBF: return d->osz == 4 && op != 0xB8 + SP ? Q_SONST : Q_NEIN;
    case 0x40 ... 0x4F: return !flags && d->osz == 4 && (op & 7) > SP ? Q_SONST : Q_NEIN;
    case 0x81: case 0x83: if (!flags && bytemaske(d)) return Q_UND; return !flags && !d->mem && d->osz == 4 && d->rm > SP && (d->reg == 0 || d->reg == 5) ? Q_SONST : Q_NEIN;
    case 0x03: if (d->mem) return !flags && d->osz == 4 && d->reg > SP && !schiefe(d) ? Q_SONST : Q_NEIN;      /* fallthrough */
    case 0x01: case 0x29: case 0x2B: return !flags && !d->mem && d->osz == 4 && (op & 2 ? d->reg : d->rm) > SP && (op & 2 ? d->rm : d->reg) != SP ? Q_SONST : Q_NEIN;
    case 0x8D: return d->osz == 4 && d->reg > SP ? Q_SONST : Q_NEIN; }
    return Q_NEIN; }
static void q_teile(const u8 *b, u8 *v){ for (int g = 0; g < 4; g++) v[g] = (u8)((b[g] & 1) | (b[g] & 2) | (b[g] & 12 ? 4 : 0)); }
/* uebersetzt ab b[0] eine Strecke von hoechstens n Befehlen; Rueckgabe: erledigte Befehle */
static int strecke(const In *b, int n, const u8 *flags, u8 (*tl)[8]){
    static u8 art[MAXI + 1], L[MAXI + 1][4]; int m = 0, lohnt = 0, ernst = 0;
    while (m < n && (art[m] = (u8)q_art(&b[m], flags[m]))) { int a = art[m]; if (a == Q_DREH) lohnt += 2; else if (a == Q_UND) lohnt++; else if ((a == Q_LADE || a == Q_ABLAGE) && (b[m].op & 1) && b[m].osz == 4 && schiefe(&b[m])) lohnt++; m++; if (a != Q_SONST) ernst = m; }
    n = ernst; if (n < 3 || lohnt < 2) return 0;
    for (int g = 0; g < 4; g++) { int t = tl[n][g]; L[n][g] = (u8)((t & 3) | (t & 4 ? 12 : 0)); }
    for (int i = n - 1; i >= 0; i--) { const In *d = &b[i]; u8 *v = L[i]; memcpy(v, L[i + 1], 4); int z = d->op & 1 ? d->osz : 1, r1 = d->reg, r2 = d->rm, k1 = 0, k2 = 0, mk; if (z == 1) { k1 = r1 >> 2; r1 &= 3; k2 = r2 >> 2; r2 &= 3; } mk = z == 4 ? 15 : z == 2 ? 3 : 1;
        switch (art[i]) {
        case Q_LADE: v[r1] &= (u8)~(mk << k1); break;
        case Q_ABLAGE: v[r1] |= (u8)(mk << k1); break;
        case Q_KOPIE: { int nach = d->op & 2 ? r1 : r2, von = d->op & 2 ? r2 : r1, kn = d->op & 2 ? k1 : k2, kv = d->op & 2 ? k2 : k1, x = v[nach] >> kn & mk; v[nach] &= (u8)~(mk << kn); v[von] |= (u8)(x << kv); break; }
        case Q_TAUSCH: { int x = v[r1] >> k1 & mk, y = v[r2] >> k2 & mk; v[r1] &= (u8)~(mk << k1); v[r2] &= (u8)~(mk << k2); v[r1] |= (u8)(y << k1); v[r2] |= (u8)(x << k2); break; }
        case Q_UND: v[d->op == 0x25 ? AX : d->rm] &= (u8)bytemaske(d); break;
        case Q_NULL: v[d->rm] = 0; break;
        case Q_DREH: { int x = v[d->op & 3]; v[d->op & 3] = (u8)((x & 1) << 3 | (x & 2) << 1 | (x & 4) >> 1 | x >> 3); break; }
        case Q_SCHIEB: { int x = v[r2], s = (int)(d->imm & 31) / 8, y = 0; if (d->osz == 2) y = (x & 12) | (x & 1) << 1 | (x & 2) >> 1; else for (int k = 0; k < 4; k++) if (x >> k & 1) { int q = d->reg == 0 || d->reg == 4 ? k - s : k + s; if (d->reg < 2) y |= 1 << (q & 3); else if (q >= 0 && q < 4) y |= 1 << q; } v[r2] = (u8)y; break; }
        default: { u8 w_[8] = { 0 }; q_teile(v, w_); teile(d, w_); for (int g = 0; g < 4; g++) { int t = w_[g], alt = v[g], neu = (t & 3) | (t & 4 ? 12 : 0); v[g] = (u8)(neu == ((alt & 3) | (alt & 12 ? 12 : 0)) ? alt : neu); } } }
        if (d->mem) { if (d->base >= 0 && d->base < 4) v[d->base] = 15; if (d->idx >= 0 && d->idx < 4) v[d->idx] = 15; } }
    alle_daheim(live_in | live); for (int g = 0; g < 4; g++) for (int k = 0; k < 4; k++) qb[g][k] = L[0][g] ? QG(g, k) : 0;
    int i;
    for (i = 0; i < n; i++) { const In *d = &b[i]; int z = d->op & 1 ? d->osz : 1, r1 = d->reg, r2 = d->rm, k1 = 0, k2 = 0, im, p; if (z == 1) { k1 = r1 >> 2; r1 &= 3; k2 = r2 >> 2; r2 &= 3; }
        if (d->mem && ((d->base >= 0 && d->base < 4 && !q_voll(d->base)) || (d->idx >= 0 && d->idx < 4 && !q_voll(d->idx)))) break;
        schief = schiefe(d); genommen = 0;
        switch (art[i]) {
        case Q_LADE: { p = ea(d, &im); u8 alt[4]; memcpy(alt, qb[r1], 4); for (int k = 0; k < z; k++) qb[r1][k1 + k] = 0;
            if (z == 4 && !schief && !q_gast(r1, -1) && !q_belegt(RX(r1))) { q_anders(r1); lw(RX(r1), p, im); for (int k = 0; k < 4; k++) qb[r1][k] = QG(r1, k); break; }
            int gut = 1; for (int k = 0; k < z; k++) { qneu[k] = 0; if (L[i + 1][r1] >> (k1 + k) & 1) { qneu[k] = (u8)q_frei(); if (!qneu[k]) gut = 0; } }
            if (!gut) { memcpy(qb[r1], alt, 4); goto aus; }
            q_anders(r1); for (int k = 0; k < z; k++) if (qneu[k]) I(4, qneu[k], p, im + k, 3); for (int k = 0; k < z; k++) qb[r1][k1 + k] = qneu[k]; break; }
        case Q_ABLAGE: { p = ea(d, &im); const u8 *q = qb[r1] + k1; int am = z > 1 && q[0] >= 64 && !(q[0] & 3); for (int k = 1; k < z; k++) if (q[k] != q[0] + k) am = 0;
            if (am && !schief) { S(z == 4 ? 2 : 1, RX((q[0] - 64) >> 2), p, im, 0x23); break; }
            if (am && schief == 2) { int r = RX((q[0] - 64) >> 2); S(1, r, p, im, 0x23); srli(t2, r, 16); S(1, t2, p, im + 2, 0x23); break; }
            for (int k = 0; k < z; k++) S(0, q_hol(q[k], t2, 0), p, im + k, 0x23); break; }
        case Q_KOPIE: { int e = !(d->op & 2), nach = e ? r2 : r1, von = e ? r1 : r2, kn = e ? k2 : k1, kv = e ? k1 : k2; u8 x[4]; memcpy(x, qb[von] + kv, (size_t)z); memcpy(qb[nach] + kn, x, (size_t)z); q_anders(nach); break; }
        case Q_TAUSCH: for (int k = 0; k < z; k++) { u8 x = qb[r1][k1 + k]; qb[r1][k1 + k] = qb[r2][k2 + k]; qb[r2][k2 + k] = x; } q_anders(r1); q_anders(r2); break;
        case Q_UND: { int g = d->op == 0x25 ? AX : d->rm, m_ = bytemaske(d); for (int k = 0; k < 4; k++) if (!(m_ >> k & 1)) qb[g][k] = QNULL; q_anders(g); break; }
        case Q_NULL: memset(qb[d->rm], QNULL, 4); q_anders(d->rm); break;
        case Q_DREH: { u8 *q = qb[d->op & 3], x = q[0]; q[0] = q[3]; q[3] = x; x = q[1]; q[1] = q[2]; q[2] = x; q_anders(d->op & 3); break; }
        case Q_SCHIEB: { u8 *q = qb[r2], x[4]; memcpy(x, q, 4); int s = (int)(d->imm & 31) / 8; if (d->osz == 2) { q[0] = x[1]; q[1] = x[0]; } else for (int k = 0; k < 4; k++) { int o = d->reg == 0 || d->reg == 4 ? k - s : k + s; q[k] = d->reg < 2 ? x[o & 3] : o >= 0 && o < 4 ? x[o] : QNULL; } q_anders(r2); break; }
        default: { int gz = -1, gq = -1; if (d->op >= 0xB8 && d->op <= 0xBB) gz = d->op & 3; else if (d->op == 0x8A || d->op == 0x8B) { if (d->reg < 4) gz = d->reg; if (!d->mem && d->rm < 4) gq = d->rm; } else if (d->op == 0x89) { if (!d->mem && d->rm < 4) gz = d->rm; if (d->reg < 4) gq = d->reg; } else if (d->op == 0x01 || d->op == 0x29) { if (d->reg < 4) gq = d->reg; } else if (d->op == 0x03 || d->op == 0x2B) { if (!d->mem && d->rm < 4) gq = d->rm; }
            if (gq >= 0 && !q_voll(gq)) goto aus; if (d->op == 0x90) break;
            if (gz >= 0) { u8 alt[4]; memcpy(alt, qb[gz], 4); memset(qb[gz], 0, 4); if (q_gast(gz, -1) || q_belegt(RX(gz))) { memcpy(qb[gz], alt, 4); goto aus; } }
            memcpy(lebt, tl[i + 1], 8); live_in = live = 0; jetzt_naechster = 0; u32 *cp0 = cp; if (befehl(d, 0) != 1) { cp = cp0; pool_leer(); fehler_strecke++; goto aus; } if (gz >= 0) for (int k = 0; k < 4; k++) qb[gz][k] = QG(gz, k); } }
        for (int g = 0; g < 4; g++) for (int k = 0; k < 4; k++) if (!(L[i + 1][g] >> k & 1) && (qb[g][k] != QG(g, k) || !L[i + 1][g])) qb[g][k] = 0; }
aus:
    q_ende(L[i]); return i; }

static In bl[MAXI]; static u8 bad[MAXI];
/* Befehle nach denen es woanders weitergeht, als der Uebersetzer weiss */
static int fremd(const In *d){ int o = d->op; if (d->esc) return o == 0x0B; return o == 0x9A || o == 0xEA || o == 0xCA || o == 0xCB || o == 0xCC || o == 0xCD || o == 0xCF || o == 0xF4 || (o == 0xFF && (d->reg == 3 || d->reg == 5)) || o == 0xE0 || o == 0xE1 || ((o == 0xC2 || o == 0xC3) && d->osz == 2) || (o == 0xDB && !d->mem && d->reg == 4) || (o == 0xDD && d->mem && (d->reg == 4 || d->reg == 6)); }
static int segm(const In *d){ int o = d->op; return !d->esc && (o == 0x07 || o == 0x1F || (o == 0x8E && (d->reg == ES || d->reg == DS)) || o == 0xC4 || o == 0xC5); }
static int zaehlt(const In *d){ return !d->esc && d->op == 0xE2; }
static int bedingt(const In *d){ return d->esc ? (d->op & 0xF0) == 0x80 : d->op >> 4 == 7; }
#include "kreis.h"
#ifdef SPRUNGSTAT                                     /* Messbau: wie oft wird jeder bedingte Vorwaertssprung ausgefuehrt und wie oft nicht genommen */
u32 ss_ip[8192], ss_n[8192][2];
static void ss_zaehl(u32 ip, int k){ u32 h = ip * 7 & 8191; while (ss_ip[h] && ss_ip[h] != ip) h = (h + 1) & 8191; ss_ip[h] = ip; addi(sp, sp, -16); sw(t0, sp, 0); sw(t1, sp, 4); li(t0, (u32)&ss_n[h][k]); lw(t1, t0, 0); addi(t1, t1, 1); sw(t1, t0, 0); lw(t0, sp, 0); lw(t1, sp, 4); addi(sp, sp, 16); }
#endif
static int grenze = MAXI; static u32 uebersetze_neu(u32 ip, int top);
#ifdef JIT_PRUEF
static int gefahr(u32 ip);
#endif
static int voll_kette(void){ return cp - kopf > 640 || n_seite > 40; }
static void rk_rueckkehr(u32 nip){ int top = Z.top; Z = leer; Z.top = 0; li(t1, nip); seite[n_seite].b = bra(BNE, t1, t2); seite[n_seite].art = 0; seite[n_seite].ip = 0; seite[n_seite++].z = Z; weiter(nip); Z.top = (u8)top; }
/* --- Kurzbefehle -----------------------------------------------------------------------------------------------------
 * Letzter Schritt: Was als 16-Bit-Befehl geht, wird einer, damit mehr Code in den Befehlscache passt. Der Code rueckt dabei zusammen; alles,
 * was in ihn hineinzeigt, zieht mit: Spruenge, tbl, karte und die noch offenen Spruenge. Sprungziele und Woerter, die spaeter noch
 * geaendert werden, bleiben auf 4 Byte ausgerichtet; dafuer bleibt notfalls ein Befehl davor lang. */
static u32 kurz(u32 i, s32 o){                         /* 16-Bit-Fassung oder 0; o: Sprungweite bei jal */
    u32 op = i & 127, d = i >> 7 & 31, f3 = i >> 12 & 7, a = i >> 15 & 31, b = i >> 20 & 31; s32 im = (s32)i >> 20; u32 k6 = ((u32)im >> 5 & 1) << 12 | ((u32)im & 31) << 2; int klein = im >= -32 && im < 32;
    if (op == 0x13 && f3 == 0) { if (!d) return !a && !im ? 1 : 0; if (!a) return klein ? 0x4001u | d << 7 | k6 : 0; if (!im) return 0x8002u | d << 7 | a << 2; return a == d && klein ? 1u | d << 7 | k6 : 0; }
    if (op == 0x13 && f3 == 1) return d && a == d && b && im < 32 ? 2u | d << 7 | b << 2 : 0;
    if (op == 0x33 && f3 == 0 && !(i >> 25) && d) { if (!a && b) return 0x8002u | d << 7 | b << 2; if (a == d && b) return 0x9002u | d << 7 | b << 2; if (b == d && a) return 0x9002u | d << 7 | a << 2; return 0; }
    if (op == 0x37) { s32 v = (s32)i >> 12; return d && d != 2 && v && v >= -32 && v < 32 ? 0x6001u | d << 7 | ((u32)v >> 5 & 1) << 12 | ((u32)v & 31) << 2 : 0; }
    if (op == 0x67 && f3 == 0) return !d && a && !im ? 0x8002u | a << 7 : 0;
    if (op == 0x6F && !d && o >= -2048 && o < 2048) { u32 u = (u32)o; return 0xA001u | (u >> 11 & 1) << 12 | (u >> 4 & 1) << 11 | (u >> 8 & 3) << 9 | (u >> 10 & 1) << 8 | (u >> 6 & 1) << 7 | (u >> 7 & 1) << 6 | (u >> 1 & 7) << 3 | (u >> 5 & 1) << 2; }
    return 0; }
static u8 k_art[N_KURZ + 1]; static u16 k_neu[N_KURZ + 1];                /* art: 1 bleibt lang, 2 ausgerichtet, 4 wird kurz, 8 faellt weg; neu: Halbworte ab Anfang */
#ifdef KURZ_PRUEF
static u32 kp_leer;
#include "kurzpruef.h"
#endif
static void kuerzen(u32 *start, int nk){
    int n = (int)(cp - start); if (n > N_KURZ || n_neu > 1024) return; memset(k_art, 0, (size_t)n + 1); u8 *t = k_art;
    for (int k = 0; k < n_neu; k++) { t[offen[neu_off[k]].w - start] |= 3; if (offen_b[neu_off[k]]) t[offen_b[neu_off[k]] - start] |= 3; }
    for (int k = nk; k < n_karte; k++) t[(u32 *)karte[k].c - start] |= 2;
    for (int i = 0; i < n; i++) { u32 w_ = start[i], op = w_ & 127; if (op == 0x63 || op == 0x6F) { s32 z = i + sprungweite(w_) / 4; if (z >= 0 && z <= n) t[z] |= 2; } else if (op == 0x17) { t[i] |= 3; for (int k = 1; k < 3 && i + k < n; k++) t[i + k] |= 1; } }
    t[n] |= 2; int h = 0, letzt = -1;
    for (int i = 0; i <= n; i++) { if (t[i] & 2) { if (h & 1) { t[letzt] &= (u8)~4; h++; } letzt = -1; } if (i == n) break; if (start[i] == LUECKE && !(t[i] & 1)) { t[i] |= 8; continue; } h += 2; if (!(t[i] & 1) && kurz(start[i], (start[i] & 127) == 0x6F ? sprungweite(start[i]) : 0)) { t[i] |= 4; letzt = i; h--; } }
    h = 0; for (int i = 0; i <= n; i++) { k_neu[i] = (u16)h; h += t[i] & 8 ? 0 : t[i] & 4 ? 1 : 2; }
#ifdef KURZ_PRUEF
    kp_vorher(start, n); static u32 ka[512]; for (int k = nk; k < n_karte && k - nk < 512; k++) ka[k - nk] = karte[k].c;
#endif
    u16 *z = (u16 *)start;
    for (int i = 0; i < n; i++) { u32 w_ = start[i], op = w_ & 127; u16 *q = z + k_neu[i]; s32 o = 0; if (t[i] & 8) continue;
        if (op == 0x63 || op == 0x6F) { o = sprungweite(w_); s32 j = i + o / 4; o = j >= 0 && j <= n ? ((s32)k_neu[j] - (s32)k_neu[i]) * 2 : o + (i * 4 - (s32)k_neu[i] * 2); w_ = op == 0x6F ? jenc((int)(w_ >> 7 & 31), o) : benc((int)(w_ >> 12 & 7), (int)(w_ >> 15 & 31), (int)(w_ >> 20 & 31), o); }
        else if (op == 0x17 && i + 1 < n && (start[i + 1] & 127) == 0x67) { u32 v = (w_ & 0xfffff000u) + (u32)((s32)start[i + 1] >> 20) + (u32)(i * 4 - (s32)k_neu[i] * 2); w_ = ((v + 0x800) & 0xfffff000u) | (w_ & 0xfff); start[i + 1] = (v & 0xfff) << 20 | (start[i + 1] & 0xfffff); }
        if (t[i] & 4) *q = (u16)kurz(w_, o); else { q[0] = (u16)w_; q[1] = (u16)(w_ >> 16); } }
#define NEU(p) ((u32)(z + k_neu[(u32 *)(p) - start]))
    for (int k = 0; k < n_kette; k++) { u32 *c = &tbl[kette[k] - LO]; if (*c >= (u32)start && *c < (u32)cp) *c = NEU(*c); }
    for (int k = nk; k < n_karte; k++) karte[k].c = NEU(karte[k].c);
    for (int k = 0; k < n_neu; k++) { s32 i = neu_off[k]; offen[i].w = (u32 *)NEU(offen[i].w); if (offen_b[i]) offen_b[i] = (u32 *)NEU(offen_b[i]); }
    cp = start + k_neu[n] / 2;
#ifdef KURZ_PRUEF
    kp_nachher(start, n, nk, ka);
#endif
}
static u32 uebersetze(u32 ip, int top){
    const u32 ip0 = ip; const int top0 = top;
    if (cp > code + CODE_WORDS - 12288) return 0;
    if (grenze == MAXI && kette_an && kalt_ende - kalt < 1024) { kalt = cp; cp += N_KALT; kalt_ende = cp; }
    while ((u32)cp & 15) w(0x13);
    n_marke = n_neu = 0; u32 *start = kopf = cp; int n, nk = n_karte; n_seite = n_kette = 0;
block:
    n = 0; naechst = 0; hier_ip = ip; merke(); eintrag(ip, top, (u32)cp); karte[n_karte].c = (u32)cp; karte[n_karte].ip = ip; if (n_karte < 59999) n_karte++;
    memset(&leer, 0, sizeof leer); for (int i = 0; i < 8; i++) leer.perm[i] = (u8)i; leer.top = (u8)top; Z = leer; pool_leer(); memset(kz, 0, sizeof kz); cxk = -1; schief = 0; live = live_in = FALL;
    if (kopf_da(ip)) { zaehl(0); seite[n_seite].art = 1; seite[n_seite].b = bra(BLT, t6, x0); seite[n_seite].ip = ip; seite[n_seite].z = Z; seite[n_seite++].n = 0; }
#ifdef SPRUNGSTAT
    int rolle = 1;
#else
    int rolle = 0;
#endif
#ifndef JIT_PRUEF                           /* der Pruefbau vergleicht Durchgang fuer Durchgang */
    kopierschleife(ip);
#endif
    u32 *cp_a = cp; const int ns_a = n_seite;
lesen:;
    u32 a = ip; int offen_ende = 1, runde = 1; n = 0;
    while (n < grenze && a - LO < N_IP) { dec(&bl[n], a);
#ifdef JIT_PRUEF
        if (n && gefahr(a)) break;
#endif
        if (bl[n].op == 0x8B && !bl[n].esc) leiter(&bl[n], a);
        In *d = &bl[n++]; a += WEITE(d); if (runde < rolle && d->imm == ip && (bedingt(d) || zaehlt(d))) { if (zaehlt(d)) d->reg = UM; else d->op ^= 1; d->imm = a; a = ip; runde++; continue; }      /* naechster Durchgang gleich dahinter */
        if (BIT(b_meist, d->ip) && bedingt(d) && d->imm > d->ip) { u32 z = d->imm; d->op ^= 1; d->imm = a; a = z; continue; }      /* meist genommen: am Ziel weiter */
        if (fremd(d)) { offen_ende = 0; break; } if (d->esc) continue; if (d->op == 0xC2 || d->op == 0xC3 || (d->op == 0xE8) || d->op == 0xE9 || d->op == 0xEB || (d->op == 0xFF && (d->reg == 2 || d->reg == 4))) { offen_ende = 0; break; } }
    if (n == grenze && offen_ende && a - LO < N_IP) { In d; int u, f, u2, f2; dec(&d, a); flg(&d, &u, &f); if (u) for (int k = n - 1; k > n - 6 && k > 0; k--) { flg(&bl[k], &u2, &f2); if (bedingt(&bl[k])) break; if (f2) { n = k; a = bl[k].ip; break; } } }      /* nicht zwischen Vergleich und Sprung trennen */
    static u8 lv[MAXI + 1]; lv[n] = (u8)(offen_ende ? leben(a, 0) : bl[n-1].op == 0xE9 || bl[n-1].op == 0xEB ? leben(bl[n-1].imm, 0) : bl[n-1].op == 0xE8 ? leben(bl[n-1].imm, 0) : bl[n-1].op == 0xC2 || bl[n-1].op == 0xC3 ? FRET : fremd(&bl[n-1]) ? FALL : 0);
    for (int i = n - 1; i >= 0; i--) { int u, f; flg(&bl[i], &u, &f); int l = lv[i + 1]; const In *d = &bl[i]; if ((d->esc && (d->op & 0xF0) == 0x80) || (!d->esc && (d->op >> 4 == 7 || d->op == 0xE2 || d->op == 0xE3))) l |= leben(d->imm, 0); if (i == n - 1 && !offen_ende) l = lv[n]; lv[i] = (u8)((l & ~f) | u); if (d->esc && (d->op & 0xF0) == 0x80) lv[i] |= (u8)l; bad[i] = (u8)l; }
    static u8 tl[MAXI + 1][8]; memset(tl[n], 7, 8);
    int byteweise = 0; for (int i = 0; i < n; i++) if (bl[i].esc ? (bl[i].op & 0xFC) == 0xC8 : (bl[i].op == 0x8B || bl[i].op == 0x89) && bl[i].mem && bl[i].osz == 4 && bl[i].reg < 4 && schiefe(&bl[i])) byteweise++; else if (byteweise && bytemaske(&bl[i])) byteweise++;
#ifndef JIT_PRUEF
    weitsicht = byteweise > 1; for (int i = 0; i < n && !weitsicht; i++) { int o = bl[i].op, z = o & 1 ? bl[i].osz : 1; if (bl[i].esc ? (o & 0xF0) == 0x90 : z < 4 && o < 0xD8 && o >> 4 != 7 && o != 0xEB) weitsicht = 1; }      /* lohnt nur, wo jemand Teile von Registern schreibt */
    if (weitsicht && offen_ende) teile_ab(a, tl[n]);
#endif
    for (int i = n - 1; i >= 0; i--) { memcpy(tl[i], tl[i + 1], 8); teile(&bl[i], tl[i]); }
    weitsicht = 0; int mehr = 0;                                       /* x86-Befehle in Kopierleitern ueber den einen hinaus */
    for (int i = 0; i < n; i++) {
        In *d = &bl[i]; if (d->esc && d->op == 0x0F) mehr += (int)d->imm * 6 - 1; memcpy(lebt, tl[i + 1], 8); live_in = lv[i]; live = bad[i]; int u = 0, f = 0; if (i + 1 < n) flg(&bl[i + 1], &u, &f); jetzt_naechster = u && !((i + 1 < n ? bad[i + 1] : 0) & ~0) && ((bl[i+1].esc && (bl[i+1].op & 0xF0) == 0x80) || (!bl[i+1].esc && bl[i+1].op >> 4 == 7));
        if (byteweise > 1) { int k = strecke(d, n - i, bad + i, tl + i); if (k) { i += k - 1; continue; } }
#ifndef OHNE_KREIS
        if (kopf_da(d->ip)) { u32 *cp0 = cp; int k = kreis(d, n - i, i + mehr, tl + i); if (k < 0) cp = cp0; if (k > 0) { jit_kreise++;
#ifdef JIT_PRUEF
            goto fertig;
#endif
            i += k - 1; continue; } }
#endif
        if (!i && !rolle) { int j = 0; while (j < n && !(bl[j].imm == ip && (bedingt(&bl[j]) || zaehlt(&bl[j])))) j++; rolle = j > 24 || j < 2 ? 1 : j > 12 ? 2 : 3; if (j < n && rolle > 1 && n > 2) { cp = cp_a; n_seite = ns_a; goto lesen; } }
        schief = schiefe(d);
        u32 *cp0 = cp; Zu z0 = Z; int ns = n_seite;
#ifdef SPRUNGSTAT
        int bs = bedingt(d) && d->imm > d->ip; if (bs) ss_zaehl(d->ip, 0);
#endif
        { int sicher = live; int e = befehl(d, i + 1 + mehr); live = sicher;
#ifdef SPRUNGSTAT
        if (bs && e == 1) ss_zaehl(d->ip, 1);
#endif
        if (e == 2) goto fertig;
        if (e <= 0) { cp = cp0; Z = z0; n_seite = ns; pool_leer(); memset(kz, 0, sizeof kz);   /* Gemerktes verwerfen genuegt, ruf_c vergisst es ohnehin */
            int ist_f = !d->esc && d->op >= 0xD8 && d->op <= 0xDF, dt = ist_f ? fpu_top(d) : 0;
            /* der Interpreter liest nur, was noch lebt, schreibt aber alle Flags */
            alle_daheim(live_in | live); ruf_c(d->ip, (void *)c_schritt); Z.top = (u8)((Z.top + dt) & 7);
            if (fremd(d)) { spaeter(d->ip + d->len); if (d->op == 0xE0 || d->op == 0xE1) spaeter(d->imm); zaehl(i + 1 + mehr); lw(t2, s0, OFS(ip)); lw(t1, s0, OFS(top)); jal(x0, st_out); goto fertig; }
            if (segm(d)) { lw(t0, s0, OFS(sb) + 4 * ES); lw(t1, s0, OFS(sb) + 4 * DS); or(t0, t0, t1); u32 *p = bra(BEQ, t0, x0); zaehl(i + 1 + mehr); raus(d->ip + d->len); fix(p); }
            else { u32 *p = bra(BGE, t6, x0); zaehl(i + 1 + mehr); raus(d->ip + d->len); fix(p); } } }      /* der Dienst will in den Hauptlauf (hw_warten) */
         }
    ausgang_ende(a, n + mehr);
fertig:
    jit_bloecke++; if (naechst) { ip = kette[n_kette++] = naechst; top = 0; goto block; }
    for (int i = 0; i < n_seite; i++) { fix(seite[i].b); Z = seite[i].z; if (!seite[i].ip) { jal(x0, st_disp); continue; }
        if (seite[i].art == 1) { raus(seite[i].ip); continue; }
        hier_ip = seite[i].hier; direkt = seite[i].b; direkt_ab = cp; ausgang(seite[i].ip, seite[i].n, seite[i].art == 2); direkt = 0; }
    if (zu_weit) { zu_weit = 0; for (int h = 0; h < 1024; h++) { s32 *q = &off_kopf[h]; s32 i = *q - 1; *q = 0; while (i >= 0) { s32 m = offen[i].naechst; if (offen[i].w >= start) { offen[i].naechst = off_frei; off_frei = i; } else { offen[i].naechst = off_kopf[h] - 1; off_kopf[h] = i + 1; } i = m; } } cp = start; n_karte = nk; for (int k = 0; k < n_kette; k++) tbl[kette[k] - LO] = 0;
        u32 r; if (kette_an) { kette_an = 0; r = uebersetze_neu(ip0, top0); kette_an = 1; } else { int g = grenze; grenze = n / 2; r = uebersetze_neu(ip0, top0); grenze = g; } return r; }
    if (n_marke < 1024) for (int i = 1; i < n_marke; i++) { u32 *m = marke[i]; int j = i; for (; j && marke[j - 1] > m; j--) marke[j] = marke[j - 1]; marke[j] = m; }      /* kommen fast sortiert an */
#ifndef OHNE_SAEUBERN
    saeubern(start, cp);
#endif
    ordnen(start, cp);
#ifndef LANG
    kuerzen(start, nk);
#endif
    return (u32)start; }
static u32 uebersetze_neu(u32 ip, int top){ return uebersetze(ip, top); }

/* --- feste Codestuecke --- */
static void sichern(int laden){
#define LS(r, o) (laden ? lw(r, s0, o) : sw(r, s0, o))
    for (int i = 0; i < 8; i++) if (i != SP) LS(RX(i), OFS(r) + 4 * i);
    if (laden) { lw(ZSP, s0, OFS(r) + 4 * SP); add(ZSP, ZSP, s1); } else { sub(t0, ZSP, s1); sw(t0, s0, OFS(r) + 4 * SP); }
    LS(t3, OFS(cf)); LS(t4, OFS(of)); LS(t5, OFS(res)); LS(t6, OFS(left));
    for (int i = 0; i < 8; i++) if (laden) flw(FPR[i], s0, OFS(st) + 4 * i); else fsw(FPR[i], s0, OFS(st) + 4 * i);
    if (laden) { I(5, t1, s0, OFS(fcw), 3); srli(t1, t1, 8); andi(t1, t1, 12); li(t0, 0x1320); srl(t1, t0, t1); andi(t1, t1, 7); w(0x00201073u | (u32)t1 << 15); } else w(0x00201073u);
}
/* 64/32-Teilung a1:a0 / a2 -> Quotient a0, Rest a1; Ruecksprung t0; zerstoert t1, t2, a2-a7, ra, ft0, ft1. Kurze Teiler: zwei glatte Teilungen. Sonst kommt der
 * Kehrwert r = 2^63 / d aus der Gleitkommaeinheit, um 1024 zu klein, damit kein Schritt ueber das Ziel schiesst; zwei Schaetzungen damit treffen den Quotienten
 * bis auf hoechstens 1. Teiler ab 2^31 und Quotienten ueber 32 Bit rechnet die C-Funktion */
static void teiler_langsam(void *f){ addi(sp, sp, -16); sw(t0, sp, 0); li(t1, (u32)f); jal(ra, st_leicht); lw(t0, sp, 0); addi(sp, sp, 16); jr(t0); }
static void teiler(void){
    st_div = cp; u32 *viel = bra(BGEU, a1, a2), *kern = cp; li(t1, 65536); u32 *gross = bra(BGEU, a2, t1);
    srli(t2, a0, 16); slli(a1, a1, 16); or(a1, a1, t2); divu(a3, a1, a2); slli(a0, a0, 16); srli(a0, a0, 16); mul(t2, a3, a2); sub(a1, a1, t2); slli(a1, a1, 16); or(a1, a1, a0);
    divu(a0, a1, a2); slli(a3, a3, 16); mul(t2, a0, a2); or(a0, a0, a3); sub(a1, a1, t2); jr(t0);
    fix(gross); u32 *riesig = bra(BLT, a2, x0); R(0x68, 1, ft0, a2, 1, 0x53); fmv_xw(a3, ft0); li(t2, 158); srli(a3, a3, 23); addi(t1, a3, 32); slli(t1, t1, 23); fmv_wx(ft1, t1); sub(a3, t2, a3);      /* a3 = k = fuehrende Nullen (1 bis 15), ft1 = 2^(63-k) */
    sll(a5, a2, a3); sll(a7, a0, a3); R(0x0c, 1, ft1, ft1, ft0, 0x53); sub(t2, x0, a3); sll(a1, a1, a3); srl(t2, a0, t2); R(0x60, 1, a4, ft1, 1, 0x53); or(a1, a1, t2);      /* a1:a7 und a5 = um k geschobene Zahlen */
    addi(a4, a4, -1024); mulhu(a6, a1, a4); slli(a6, a6, 1); mul(t1, a6, a5); mulhu(t2, a6, a5); sltu(a3, a7, t1); sub(a7, a7, t1); sub(a1, a1, t2); sub(a1, a1, a3);      /* Rest jetzt unter 2^44 */
    slli(a1, a1, 20); srli(a7, a7, 12); or(a1, a1, a7); mulhu(t1, a1, a4); srli(t1, t1, 19); add(a6, a6, t1); mul(t2, a6, a2); sub(a1, a0, t2); mv(a0, a6); u32 *gut = bra(BLTU, a1, a2); sub(a1, a1, a2); addi(a0, a0, 1); fix(gut); jr(t0);
    fix(riesig);
    fix(viel); teiler_langsam(h_div);
#define GEGEN() (xor(a0, a0, t1), xor(a1, a1, t1), sub(a0, a0, t1), seqz(a3, a0), and(a3, a3, t1), add(a1, a1, a3), xor(a2, a2, t2), sub(a2, a2, t2))
    st_idiv = cp; srai(t1, a1, 31); srai(t2, a2, 31); GEGEN(); viel = bra(BGEU, a1, a2); addi(sp, sp, -16); xor(t2, t2, t1); sw(t0, sp, 0); sw(t1, sp, 4); sw(t2, sp, 8); jal(t0, kern);
    lw(t2, sp, 8); lw(t1, sp, 4); lw(t0, sp, 0); addi(sp, sp, 16); xor(a0, a0, t2); xor(a1, a1, t1); sub(a0, a0, t2); sub(a1, a1, t1); jr(t0);
    fix(viel); GEGEN(); teiler_langsam(h_idiv); }
#ifdef JIT_PRUEF                                        /* Zufallszahlen gegen C */
static u64 t_ruf(u32 *f, u32 lo, u32 hi, u32 b){ register u32 x __asm__("a0") = lo, y __asm__("a1") = hi, c __asm__("a2") = b, z __asm__("a3") = (u32)f; __asm__ volatile("jalr t0, 0(a3)" : "+r"(x), "+r"(y), "+r"(c), "+r"(z) : : "t0", "t1", "t2", "a4", "a5", "a6", "a7", "ra", "ft0", "memory"); return (u64)y << 32 | x; }
static void teiler_pruefen(void){ static int fertig; if (fertig++) return; u32 z = 12345, f = 0;
#define ZUF() (z = z * 1664525u + 1013904223u, z ^ z >> 15)
    for (u32 i = 0; i < 300000; i++) { u32 b = ZUF() >> (ZUF() & 31), lo = ZUF(), hi = ZUF() >> (ZUF() & 31); if (!(i & 7)) lo = i & 8 ? 0 : ~0u; if (!(i & 15)) b |= 0xFFFF0000u >> (i >> 4 & 15); if (i & 32 && b) hi %= b; if (!(i & 63) && b) hi = b - 1; if (!b) b = 1; if (hi < b && t_ruf(st_div, lo, hi, b) != h_div(lo, hi, b)) f++;
        if (i & 64) b = -b; s64 v = (s64)((u64)hi << 32 | lo); u32 ub = (s32)b < 0 ? -b : b; if (i & 128) v = -v; if (((u64)(v < 0 ? -v : v) >> 32) < ub && t_ruf(st_idiv, (u32)v, (u32)((u64)v >> 32), b) != h_idiv((u32)v, (u32)((u64)v >> 32), (s32)b)) f++; }
    plat_log("TEILER %u Fehler\n", (unsigned)f); }
#endif
static void jit_init(void){
    cp = code; static const u8 S_[13] = { ra, s0, s1, s2, s3, s4, s5, s6, s7, s8_, s9, s10, s11 };
    st_enter = cp; addi(sp, sp, -96); for (int i = 0; i < 13; i++) sw(S_[i], sp, 4 * i); for (int i = 0; i < 8; i++) fsw(FPR[i], sp, 56 + 4 * i);
    li(s0, (u32)&cpu); li(s1, (u32)gm); mv(t2, a0); sichern(1); jr(t2);
    st_out = cp; sw(t2, s0, OFS(ip)); sw(t1, s0, OFS(top)); sichern(0); for (int i = 0; i < 13; i++) lw(S_[i], sp, 4 * i); for (int i = 0; i < 8; i++) flw(FPR[i], sp, 56 + 4 * i); addi(sp, sp, 96); jr(ra);
    st_disp = cp; { li(t0, LO); sub(t0, t2, t0); li(t1, N_IP); u32 *p = bra(BGEU, t0, t1); slli(t0, t0, 2); li(t1, (u32)tbl); add(t0, t0, t1); lw(a0, t0, 0); u32 *q = bra(BEQ, a0, x0); jr(a0); fix(p); fix(q); mv(t1, x0); jal(x0, st_out); }
    st_disp8 = cp; { andi(t0, t2, 1023); slli(t0, t0, 3); li(a0, (u32)flink); add(t0, t0, a0); lw(a0, t0, 0); slli(a1, t2, 3); or(a1, a1, t1); u32 *p = bra(BNE, a0, a1); lw(a0, t0, 4); jr(a0); fix(p); jal(x0, st_out); }
    st_ruf = cp; sw(t2, s0, OFS(ip)); sw(t1, s0, OFS(top)); addi(sp, sp, -16); sw(ra, sp, 0); sichern(0); I(0, ra, a0, 0, 0x67); sichern(1); lw(ra, sp, 0); addi(sp, sp, 16); jr(ra);
    st_leicht = cp; addi(sp, sp, -32); sw(ra, sp, 0); sw(t3, sp, 4); sw(t4, sp, 8); sw(t5, sp, 12); sw(t6, sp, 16); I(0, ra, t1, 0, 0x67); lw(ra, sp, 0); lw(t3, sp, 4); lw(t4, sp, 8); lw(t5, sp, 12); lw(t6, sp, 16); addi(sp, sp, 32); jr(ra);
    /* float-Bits in a0, Betrag >= 2^31 -> 64-Bit-Ganzzahl a0,a1; benutzt t1,t2; Ruecksprung t0 */
    st_ftol = cp; { slli(t1, a0, 1); srli(t1, t1, 24); addi(t1, t1, -150); srai(t2, a0, 31); slli(a0, a0, 9); srli(a0, a0, 9); w(0x00800000u | (u32)a1 << 7 | 0x37); or(a0, a0, a1); li(a1, 32); u32 *g = bra(BGEU, t1, a1); sub(a1, a1, t1); srl(a1, a0, a1); sll(a0, a0, t1); u32 *e = bra(BEQ, x0, x0); fix(g); addi(t1, t1, -32); sll(a1, a0, t1); mv(a0, x0); fix(e);
        xor(a0, a0, t2); xor(a1, a1, t2); sub(a0, a0, t2); sltu(t1, a0, t2); (void)0; { /* +1 bei negativem Vorzeichen: Uebertrag nur, wenn a0 danach 0 ist */ seqz(t1, a0); and(t1, t1, t2); sub(a1, a1, x0); andi(t1, t1, 1); add(a1, a1, t1); } jr(t0); }
    /* double (a0 = tief, a1 = hoch) -> float in a0, gerundet; benutzt t1; Ruecksprung t0 */
    st_d2f = cp; { srli(t1, a1, 20); andi(t1, t1, 0x7ff); addi(t1, t1, -896); u32 *kl = bra(BGE, x0, t1); li(ra, 255); u32 *gr = bra(BGE, t1, ra);
        slli(t1, t1, 23); slli(ra, a1, 12); srli(ra, ra, 9); or(t1, t1, ra); srli(ra, a0, 29); or(t1, t1, ra); srli(a1, a1, 31); slli(a1, a1, 31); or(t1, t1, a1);
        slli(a0, a0, 3); li(ra, 0x80000000u); u32 *ab = bra(BLTU, a0, ra); u32 *auf = bra(BNE, a0, ra); andi(ra, t1, 1); add(t1, t1, ra); fix(ab); mv(a0, t1); jr(t0); fix(auf); addi(a0, t1, 1); jr(t0);
        fix(kl); srli(a0, a1, 31); slli(a0, a0, 31); jr(t0); fix(gr); srli(a0, a1, 31); slli(a0, a0, 31); li(t1, 0x7F800000); or(a0, a0, t1); jr(t0); }
    /* float in a0 -> double (a0 = tief, a1 = hoch); benutzt t1 */
    st_f2d = cp; { srli(t1, a0, 23); andi(t1, t1, 255); u32 *nu = bra(BEQ, t1, x0); addi(t1, t1, 896); slli(t1, t1, 20); srli(a1, a0, 31); slli(a1, a1, 31); or(t1, t1, a1); slli(a1, a0, 9); srli(a1, a1, 12); or(a1, a1, t1); slli(a0, a0, 29); jr(t0); fix(nu); srli(a1, a0, 31); slli(a1, a1, 31); mv(a0, x0); jr(t0); }
    teiler();
    kalt = kalt_ende = 0; for (int i = 0; i < 256; i++) cpu.rk[i] = (u32)st_disp - RK_WEG;
#ifdef LAGE                                            /* Messbau: alles um LAGE Worte verschoben, zeigt die Streuung durch die Lage im Befehlscache */
    cp += LAGE;
#endif
    __asm__ volatile("fence\n.word 0x0000100f"); }
static u32 *sprungziel(u32 *p){ u32 i = *p; s32 o = (s32)((i >> 31 ? 0xFFF00000u : 0) | (i & 0xFF000) | (i >> 9 & 0x800) | (i >> 20 & 0x7FE)); return p + o / 4; }
static void verketten(u32 ip, int top, u32 c){           /* wartende Spruenge auf (ip, top) eintragen */
    s32 *q = &off_kopf[OFFH(ip)]; s32 i = *q - 1; *q = 0; while (i >= 0) { s32 m = offen[i].naechst, o = weg(offen[i].w, (u32 *)c); if (offen[i].ip == ip && offen[i].top == (u32)top) { u32 alt = *offen[i].w; if (offen_b[i] && nah_genug(offen_b[i], (u32 *)c)) umbiegen(offen_b[i], (u32 *)c);
        if (o >= -0x100000 && o < 0x100000) *offen[i].w = jenc((int)(alt >> 7 & 31), o); else weit_stueck(sprungziel(offen[i].w), c); offen[i].naechst = off_frei; off_frei = i; } else { offen[i].naechst = *q - 1; *q = i + 1; } i = m; } }
#ifdef MESSEN                                           /* Messbau: Zeit und Zahl der Uebersetzungen mitten im Lauf */
static u32 jit_finde_(u32 ip, int top); u32 jit_us; u32 jit_finde(u32 ip, int top){ u32 c = nachschlag(ip, top); if (c) return c; u32 t = plat_us(); c = jit_finde_(ip, top); jit_us += plat_us() - t; return c; }
static u32 jit_finde_(u32 ip, int top){
#else
u32 jit_finde(u32 ip, int top){
#endif
    u32 c = nachschlag(ip, top); if (c) return c;
#ifdef NEUIP                                            /* Messbau: was trotz Vorrat noch mittendrin uebersetzt wird */
    if (jit_vor_n > 100) printf("NEU %u %x %d\n", (unsigned)(plat_us() / 1000), (unsigned)ip, top);
#endif
    n_folgt = folgt_da = 0; c = uebersetze(ip, top); if (!c) return 0; verketten(ip, top, c); for (int k = 0; k < n_kette; k++) verketten(kette[k], 0, tbl[kette[k] - LO]);
    for (int z = 1; z < JIT_STAPEL && folgt_da < n_folgt; ) { u32 a = folgt[folgt_da].ip; int t = (int)folgt[folgt_da++].top; if (nachschlag(a, t)) continue; u32 b = uebersetze(a, t); if (!b) break; verketten(a, t, b); for (int k = 0; k < n_kette; k++) verketten(kette[k], 0, tbl[kette[k] - LO]); z++; }
    jit_worte = (u32)(cp - code); jit_ende = (u32)cp; jit_leerungen++; __asm__ volatile("fence\n.word 0x0000100f"); return c; }
static int spaet_naechst(u32 *ip){
    for (;;) { while (!sp_n) { if (zeiger_da) return 0; zeiger_da = 1; for (u32 i = 0; i < N_IP; i++) if (code_zeiger[i >> 3] >> (i & 7) & 1 && !tbl[i]) spaeter(LO + i); }
        u32 k = sp_ip / 32, v = b_spaet[k] & ~0u << (sp_ip & 31); while (!v) { if (++k > N_IP / 32) k = 0; v = b_spaet[k]; }
        u32 i = k * 32 + (u32)__builtin_ctz(v); b_spaet[k] &= ~(1u << (i & 31)); sp_n--; sp_ip = i + 1; if (!tbl[i]) { *ip = LO + i; return 1; } } }
/* Hinter jit_voraus() muss jit_spuelen() kommen, ehe wieder Uebersetztes laeuft */
static int frisch; void jit_spuelen(void){ if (!frisch) return; frisch = 0; jit_worte = (u32)(cp - code); jit_ende = (u32)cp; jit_leerungen++; __asm__ volatile("fence\n.word 0x0000100f"); }
int jit_voraus(u32 us){                                 /* 0 = nichts mehr zu tun */
    if (!cp) return 0; u32 t0 = plat_us(), a; do { if (cp > code + CODE_VORAUS || n_karte > 45000 || !spaet_naechst(&a)) return 0;
        n_folgt = folgt_da = 0; frisch = 1; u32 c = uebersetze(a, 0); if (c) { verketten(a, 0, c); for (int k = 0; k < n_kette; k++) verketten(kette[k], 0, tbl[kette[k] - LO]); jit_vor_n += (u32)n_kette + 1; } } while (plat_us() - t0 < us);
    return 1; }
static int voll(void){ return cp > code + CODE_WORDS - 24576 || n_tab8 > N8 * 3 / 4 || n_karte > 58000; }
static void leeren(void){
#ifdef KURZ_PRUEF
    kp_leer++;
#endif
    memset(tbl, 0, sizeof tbl); memset(tab8, 0, sizeof tab8); memset(flink, 0, sizeof flink); memset(tafel, 0, sizeof tafel); n_tafel = 0; memset(off_kopf, 0, sizeof off_kopf); n_tab8 = n_offen = n_karte = 0; off_frei = -1; cpu.nach = 0; jit_init();
    sp_ip = sp_n = 0; zeiger_da = 0; memset(b_spaet, 0, sizeof b_spaet); }
/* Jede Bytefolge, die ein direkter Sprung nach hinten sein kann, merkt ihr Ziel vor, kurze Spruenge in b_nah (siehe kopf_da). Falsche Treffer kosten nur einen Befehl am Blockanfang */
static void koepfe(void){ for (u32 a = LO; a + 6 < LO + N_IP; a++) { u8 c = gm[a], *f = b_kopf; u32 z = ~0u; if ((c >> 4 == 7 || c == 0xEB || c == 0xE2 || c == 0xE3) && gm[a + 1] > 127) z = a + 2 + (u32)(s32)(s8)gm[a + 1], f = b_nah; else if (c == 0xE9 || (c == 0x0F && gm[a + 1] >> 4 == 8)) { u32 l = c == 0xE9 ? 5 : 6; z = a + l + r32(a + l - 4); } if (z < a + 6 && z - LO < N_IP) f[(z - LO) >> 3] |= (u8)(1u << (z & 7)); } }
void jit_start(void){ koepfe();
#ifndef SPRUNGSTAT
    for (unsigned i = 0; i < sizeof MEIST / sizeof *MEIST; i++) b_meist[(MEIST[i] - LO) >> 3] |= (u8)(1u << (MEIST[i] & 7));
#endif
    for (unsigned i = 0; i < sizeof SCHIEF / sizeof *SCHIEF; i++) { u32 a = SCHIEF[i] & 0x7FFFFFFF; b_schief[a >> 3] |= (u8)(1u << (a & 7)); if (SCHIEF[i] >> 31) b_gerade[a >> 3] |= (u8)(1u << (a & 7)); } for (unsigned i = 0; i < sizeof STELLEN / sizeof *STELLEN; i++) b_stelle[(STELLEN[i] - LO) >> 3] |= (u8)(1u << (STELLEN[i] & 7)); leeren(); }
#ifdef JIT_PRUEF
#include <stdio.h>
#include "pruef.h"
#else
#define pruefe(c) 0
#endif
void jit_lauf(s32 schleifen){
#ifdef JIT_PRUEF
    teiler_pruefen();
#endif
    cpu.left = schleifen;
    while (cpu.left >= 0) {
        if (cpu.sb[ES] | cpu.sb[DS] || cpu.ip - LO >= N_IP) { do { cpu_step(); jit_schritte++; cpu.left--; } while (cpu.left >= 0 && (cpu.sb[ES] | cpu.sb[DS] || cpu.ip - LO >= N_IP) && !dos_ende); if (dos_ende) return; continue; }
        if (voll()) leeren();
        u32 c = jit_finde(cpu.ip, (int)cpu.top); if (!c) { leeren(); continue; }
        if (cpu.top) { u32 h = cpu.ip & 1023; flink[h].key = cpu.ip << 3 | cpu.top; flink[h].c = c; } jit_raus++;
        if (cpu.nach) { u32 k = (cpu.nach - (u32)tafel) / 4; if (!cpu.top && r32(tafel_n[k >> 8] + (k & 255) * 4) == cpu.ip) { tafel[k >> 8][k & 255] = c;
#ifdef TAFEL_PRUEF
            tafel_ip[k >> 8][k & 255] = cpu.ip;
#endif
            } cpu.nach = 0; }
#ifdef TAFEL_PRUEF
        { static u32 z, m; if (!(++z % 2000)) { for (int i = 0; i < n_tafel; i++) for (u32 j = 0; j < 256; j++) if (tafel[i][j]) { m++; if (r32(tafel_n[i] + 4 * j) != tafel_ip[i][j]) plat_log("TAFEL %x umgeschrieben\n", (unsigned)(tafel_n[i] + 4 * j)); } if (!(z % 200000)) plat_log("TAFEL %u Eintraege geprueft, %d Tafeln\n", (unsigned)m, n_tafel); } }
#endif
        if (pruefe(c)) continue;
        ((void (*)(u32))st_enter)(c); if (dos_ende) return; } }
#endif
