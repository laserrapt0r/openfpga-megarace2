/* SPDX-License-Identifier: GPL-3.0-or-later */
/* hw.c - Zeitgeber, Interruptverteiler, Tastatur, VGA-Register */
#include "dos.h"
u8 dac[768]; int dac_neu, pal_folgt; u32 pal_nr; int maus_x, maus_y, maus_k, maus_dx, maus_dy; u32 maus_zeit;
static u32 irr, imr, isr, last_us, pit_teil, pit_soll, pit_zaehl; static int pit_hi, pit_rw = 3, pit_halt; static u32 pit_wert; static u8 p61;
static int dac_w, dac_r, seq_i, crtc_i, gfx_i; static u8 seqr[8], crtc[32], gfxr[16];
static u8 kq[64], kz[64], kb, kbz; static u32 kq_h, kq_t, kb_us;
int hw_taste(int s, int an, int z){ if (kq_h - kq_t > 60) return 0; if (s & 0x100) kz[kq_h & 63] = 1, kq[kq_h++ & 63] = 0xE0; kz[kq_h & 63] = (u8)z; kq[kq_h++ & 63] = (u8)((s & 0x7F) | (an ? 0 : 0x80)); return 1; }
/* Knoepfe (wer 1) und USB-Tastatur (wer 2) koennen dieselbe Taste halten: Das Spiel erfaehrt nur, wann sie gedrueckt und wann sie von beiden losgelassen ist */
int hw_taste_von(int wer, int s, int an, int z){ static u8 h[0x200]; int neu = an ? h[s] | wer : h[s] & ~wer; if (!h[s] != !neu && !hw_taste(s, an, z)) return 0; h[s] = (u8)neu; return 1; }
int hw_taste_leer(void){ return kq_h == kq_t; }
/* BIOS-Tastenpuffer */
static const char tz[] = "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
int taste_zu(int z){ if (z >= 'A' && z <= 'Z') z += 32; for (int i = 2; i < (int)sizeof tz - 1; i++) if (z && tz[i] == z) return i; return 0; }      /* Zeichen -> Taste */
void bios_ablegen(u32 v){ u32 t = r16(0x41C), n = t + 2 == 0x3E ? 0x1E : t + 2; if (n != r16(0x41A)) { w16(0x400 + t, v); w16(0x41C, n); } }      /* Scancode << 8 | Zeichen */
void bios_int9(void){ u32 s = kb; if (!(s & 0x80) && s < 0x59 && kbz != 1) bios_ablegen(s << 8 | (kbz ? kbz : s < sizeof tz - 1 ? (u8)tz[s] : 0)); io_out(0x20, 0x20, 1); }
int bios_taste(int weg){ u32 k = r16(0x41A); if (k == r16(0x41C)) return -1; int v = (int)r16(0x400 + k); if (weg) w16(0x41A, k + 2 == 0x3E ? 0x1E : k + 2); return v; }
void hw_init(void){ irr = imr = isr = 0; last_us = plat_us(); pit_soll = pit_zaehl = 65536; for (int i = 0; i < 48; i++) dac[i] = (u8)((i / 3 >> (2 - i % 3) & 1) * 42 + (i / 3 & 8 ? 21 : 0)); dac_neu = 1; }
static void takt(void){
    u32 t = plat_us(), d = t - last_us; last_us = t; if (d > 200000) d = 200000;
    u64 x = (u64)d * 1251142u + pit_teil; u32 k = (u32)(x >> 20); pit_teil = (u32)x & 0xFFFFF;
    if (k < pit_zaehl) pit_zaehl -= k; else { k -= pit_zaehl; pit_zaehl = pit_soll - k % pit_soll; irr |= 1; }
    if (kq_h != kq_t && !((irr | isr) & 2) && t - kb_us > 1000) { kbz = kz[kq_t & 63]; kb = kq[kq_t++ & 63]; kb_us = t; irr |= 2; } }
int hw_faellig(void){ takt(); ton_takt(); u32 p = irr & ~imr; p &= -p; return cpu.iff && p && !(isr && p >= (isr & -isr)); }
/* So viele Mikrosekunden kommt sicher keine Unterbrechung vom Zeitgeber oder der Tastatur; 0 = es steht schon etwas an */
u32 hw_frei_us(void){ takt(); if (!cpu.iff || (irr & ~imr) || isr || kq_h != kq_t) return 0; return pit_zaehl * 53 / 64; }
/* Steht eine Taste an, darf der Hauptlauf nur kurze Stuecke laufen: Sie kommt wie am PC gleich nach dem Ende der Zeitgeberroutine dran. In rechenintensiven
 * Menues ist sonst bei jeder Abfrage schon der naechste Takt faellig, der Vorrang hat, und die Tastatur bleibt stumm */
int hw_taste_wartet(void){ return (irr & ~imr & 2) != 0; }
void hw_poll(void){ takt(); ton_takt(); u32 p = irr & ~imr; if (!cpu.iff || !p) return; p &= -p; if (isr && p >= (isr & -isr)) return; irr &= ~p; isr |= p; cpu_int(8 + __builtin_ctz(p)); }
void hw_modus(void){ crtc[9] = 0x41; seqr[4] = 0x0E; }       /* Modus 13h: 200 Zeilen, jede doppelt, Ebenen verkettet */
u32 io_in(u32 p, int z){
    if (z > 1) return io_in(p, 1) | io_in(p + 1, 1) << 8;
    switch (p) { case 0x20: return irr; case 0x21: return imr; case 0xA1: return 0; case 0x60: return kb; case 0x64: return 0x14; case 0x61: return (p61 & 15) | (plat_us() / 15 & 1) << 4;
    case 0x40: { takt(); u32 v = pit_halt ? pit_wert : pit_zaehl; if (pit_rw == 1) { pit_halt = 0; return v & 255; } if (pit_rw == 2) { pit_halt = 0; return v >> 8 & 255; } pit_hi ^= 1; if (pit_hi) return v & 255; pit_halt = 0; return v >> 8 & 255; }
    case 0x3C6: return 255; case 0x3C8: return (u32)dac_w / 3; case 0x3C9: { u8 v = dac[dac_r]; dac_r = (dac_r + 1) % 768; return v; } case 0x3C4: return (u32)seq_i; case 0x3C5: return seqr[seq_i]; case 0x3CC: return 0x63; case 0x3CE: return (u32)gfx_i; case 0x3CF: return gfxr[gfx_i]; case 0x3D4: return (u32)crtc_i; case 0x3D5: return crtc[crtc_i];
    case 0x3DA: { if (spiel_ruecklauf_egal()) { static u32 w; w ^= 9; return w; } static u32 vor; u32 j = plat_us(), v = j - vor, t = j % 14286; vor = j; if (v < 1000 && t > 13174 && t < 13174 + v) return 9;      /* Ruecklauf zwischen zwei Abfragen: nicht verpassen */
        return t >= 13110 && t < 13175 ? 9 : t >= 12726 ? 1 : (t & 31) >= 26; } case 0x201: return 0xF0 | 0; }
    { static u8 da[128]; if (p < 1024 && !(da[p >> 3] >> (p & 7) & 1)) { da[p >> 3] |= (u8)(1 << (p & 7)); plat_log("in %x bei %x\n", (unsigned)p, (unsigned)cpu.ip); } } return 255; }
void io_out(u32 p, u32 v, int z){
    if (z > 1) { io_out(p, v & 255, 1); io_out(p + 1, v >> 8 & 255, 1); return; } v &= 255;
    switch (p) { case 0x20: if (v == 0x20) isr &= isr - 1; else if ((v & 0xF8) == 0x60) isr &= ~(1u << (v & 7)); return; case 0x21: imr = v; return; case 0xA0: case 0xA1: return;
    case 0x43: if (v >> 6) return; if (!(v >> 4 & 3)) { takt(); pit_wert = pit_zaehl; pit_halt = 1; pit_hi = 0; return; } pit_rw = (int)(v >> 4 & 3); pit_hi = 0; return;
    case 0x40: if (pit_rw == 1) pit_soll = v; else if (pit_rw == 2) pit_soll = v << 8; else { static u32 lo; pit_hi ^= 1; if (pit_hi) { lo = v; return; } pit_soll = lo | v << 8; } if (!pit_soll) pit_soll = 65536; takt(); if (pit_zaehl > pit_soll) pit_zaehl = pit_soll; return;
    case 0x61: p61 = (u8)v; return; case 0x3C7: dac_r = (int)v * 3; return; case 0x3C8: dac_w = (int)v * 3; return; case 0x3C9: dac[dac_w] = v & 63; dac_w = (dac_w + 1) % 768; dac_neu = 1; pal_folgt = 0; return;
    case 0x3C4: seq_i = v & 7; return; case 0x3C5: seqr[seq_i] = (u8)v; if (seq_i == 4 && !(v & 8)) bild_planar(!(crtc[9] & 0x9F)); return; case 0x3CE: gfx_i = v & 15; return; case 0x3CF: gfxr[gfx_i] = (u8)v; return; case 0x3D4: crtc_i = v & 31; return; case 0x3D5: crtc[crtc_i] = (u8)v; if (crtc_i == 9 && !(seqr[4] & 8)) bild_planar(!(v & 0x9F)); if (crtc_i == 12) { bild_start = v << 10; bild_neu = bild_seite = 1; pal_folgt = spiel_palette_folgt(); hw_warten(); }      /* gleich anzeigen: sonst faengt das Spiel schon das naechste Bild an, und dieses muss kopiert werden */
        return;
    case 0x3C0: case 0x3C2: case 0x3C6: case 0x201: case 0x42: case 0x80: case 0x12C: return; }
    { static u8 da[128]; if (p < 1024 && !(da[p >> 3] >> (p & 7) & 1)) { da[p >> 3] |= (u8)(1 << (p & 7)); plat_log("out %x,%x bei %x\n", (unsigned)p, (unsigned)v, (unsigned)cpu.ip); } } }
