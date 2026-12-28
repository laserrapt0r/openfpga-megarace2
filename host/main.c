/* SPDX-License-Identifier: GPL-3.0-or-later */
/* main.c - Lauf am PC ohne Fenster: Interpreter, Uhr nach Befehlszahl, Bilder als PPM.
 * mr2 <Ordner mit megarace2.zip und megarace2.gog> <Ausgabe> <Sekunden> [Programmargumente]; Umgebung: MIPS, JEDES (ms), TASTEN="ms:scan,..." */
#include "../src/dos.h"
#include "../src/platte.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <sys/stat.h>
static double mips = 60; static const char *aus;
u32 plat_us(void){ return (u32)((double)cpu.n / mips); }
void plat_pause(u32 us){ cpu.n += (u64)(us * mips); }
void plat_log(const char *f, ...){ va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
void plat_ende(int c){ fprintf(stderr, "Ende bei %x n=%llu\n", (unsigned)cpu.ip, (unsigned long long)cpu.n); exit(c); }
static FILE *tonf; u32 ton_rate; int ton_fmt;
void plat_ton(const u8 *p, u32 n, u32 rate, int fmt){ if (!tonf) { char w[300]; snprintf(w, sizeof w, "%s/ton.raw", aus); tonf = fopen(w, "wb"); } ton_rate = rate; ton_fmt = fmt; fwrite(p, 1u << ((fmt & 1) + (fmt >> 1)), n, tonf); }
void hw_warten(void){ cpu.n += 500; }
void jit_lauf(s32 n){ while (n-- && cpu.ip != VOR_ENDE) cpu_step(); }      /* nur fuer vorab.c; am PC gibt es keinen Vorrat */
/* Spieldaten: <Ordner>/megarace2.zip und <Ordner>/megarace2.gog */
static FILE *rohf[2]; u64 gelesen;
int roh_lesen(int was, u32 ab, void *p, u32 n){ gelesen += n; return !fseek(rohf[was], ab, SEEK_SET) && fread(p, 1, n, rohf[was]) == n; }
int roh_bereit(u32 ab, u32 n){ (void)ab; (void)n; return 1; }
void roh_voraus(u32 ab, u32 ende){ (void)ab; (void)ende; }
u32 roh_groesse(int was){ fseek(rohf[was], 0, SEEK_END); return (u32)ftell(rohf[was]); }
void geschrieben(void);
void sichern_nachholen(void){ }
void sichern_faellig(void){ geschrieben(); }
void geschrieben(void){ static u8 b[1 << 20]; u32 n = platte_sichern(b, sizeof b); char w[300]; snprintf(w, sizeof w, "%s/sicherung.bin", aus); FILE *f = fopen(w, "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } plat_log("gesichert: %u Byte\n", (unsigned)n); }
static void ppm(u32 ms){ if (!bild_b) return; vesa_banken(); char w[300]; snprintf(w, sizeof w, "%s/b%07u.ppm", aus, (unsigned)ms); FILE *f = fopen(w, "wb"); if (!f) return; fprintf(f, "P6 %d %d 255\n", bild_b, bild_h); const u8 *q = vram + bild_start; for (int i = 0; i < bild_b * bild_h; i++) { const u8 *c = dac + 3 * q[i]; u8 z[3] = { (u8)(c[0] * 255 / 63), (u8)(c[1] * 255 / 63), (u8)(c[2] * 255 / 63) }; fwrite(z, 1, 3, f); } fclose(f); }
/* SPUR=ms: ab dann die letzten Rufe merken und beim Umschalten auf Textmodus ausgeben */
static int stat_an; static u32 spur, sp_v[256], sp_z[256], sp_n; static u32 aus_ip;
static int spur_step(void){ u32 a = cpu.ip, s = cpu.r[SP]; int e = cpu_step(); if (plat_us() / 1000 >= spur && cpu.r[SP] == s - 4 && (cpu.ip < a || cpu.ip > a + 7)) { sp_v[sp_n & 255] = a; sp_z[sp_n++ & 255] = cpu.ip; } if (!aus_ip && plat_us() / 1000 >= spur && bild_modus == 3) { aus_ip = 1; for (u32 i = sp_n > 70 ? sp_n - 70 : 0; i < sp_n; i++) plat_log("R %x -> %x\n", (unsigned)sp_v[i & 255], (unsigned)sp_z[i & 255]); for (int i = 0; i < 64; i++) { u32 w = r32(cpu.r[SP] + 4u * (u32)i); if (w - LO < N_IP) plat_log("S+%x %x\n", i * 4, (unsigned)w); } } return e; }
int main(int c, char **v){
    if (c < 4) return 1; aus = v[2]; mkdir(aus, 0755); if (getenv("MIPS")) mips = atof(getenv("MIPS")); u32 jedes = getenv("JEDES") ? (u32)atoi(getenv("JEDES")) : 1000; const char *t = getenv("TASTEN"), *mt = getenv("MAUS");
    gm = calloc(1, GAST_ALLES); vram = calloc(1, VRAM_GROSS); char w[512]; for (int i = 0; i < 2; i++) { snprintf(w, sizeof w, "%s/megarace2.%s", v[1], i ? "zip" : "gog"); rohf[i] = fopen(w, "rb"); if (!rohf[i]) { fprintf(stderr, "%s fehlt\n", w); return 2; } }
    int e = platte_start(); if (e) { fprintf(stderr, "Spieldaten: Fehler %d\n", e); return 2; } if (getenv("SICHERUNG")) { FILE *f = fopen(getenv("SICHERUNG"), "rb"); static u8 b[1 << 20]; if (f) { platte_laden(b, (u32)fread(b, 1, sizeof b, f)); fclose(f); } }
    if (getenv("VORGABE")) platte_vorgabe();
    u32 n; u8 *b = platte_holen("M.EXE", &n); if (!b) return 2;
    e = le_laden(b, n); if (e) { printf("Laden: Fehler %d\n", e); return 3; } char a[128] = ""; for (int i = 4; i < c; i++) { strcat(a, i > 4 ? " " : ""); strcat(a, v[i]); } if (spiel_vorbereiten(b, n)) return 5; dos_start(a); hw_init();
    u64 bis = (u64)(atof(v[3]) * 1e6 * mips); u32 nb = 0; stat_an = getenv("STAT") != 0; spur = getenv("SPUR") ? (u32)atoi(getenv("SPUR")) : 0; u32 wo[N_IP >> 4]; memset(wo, 0, sizeof wo); int prof = getenv("PROFIL") != 0; u32 pv = prof ? (u32)atoi(getenv("PROFIL")) : 0;
    while (cpu.n < bis && !dos_ende) { for (int i = 0; i < 200; i++) if (spur ? !spur_step() : !cpu_step()) { plat_log("ausserhalb: %x\n", (unsigned)cpu.ip); goto aus; } hw_poll(); u32 ms = plat_us() / 1000; { static const char *z; static int an; static u32 e; if (!an) { an = 1; z = getenv("CHEATS"); } while (z && *z && (u32)atoi(z) <= ms) { unsigned m, w; if (sscanf(z, "%u:%x", &m, &w) == 2) e = w; z = strchr(z, ','); if (z) z++; } spiel_cheats(e); }      /* ms:Einstellung (hex), s. dos.h */ if (prof && ms >= pv && cpu.ip - LO < N_IP) wo[(cpu.ip - LO) >> 4]++;
        { static u32 bs, zb, zs; static u64 zn; if (bild_neu) { bild_neu = 0; if (bild_start != bs || bild_modus > 0xFF) { bs = bild_start; zb++; } } if (stat_an && ms >= zs + 1000) { plat_log("STAT %u s: %u Bilder, %llu Befehle, %llu KB gelesen\n", (unsigned)ms / 1000, (unsigned)zb, (unsigned long long)(cpu.n - zn), (unsigned long long)gelesen / 1024); zs = ms; zn = cpu.n; zb = 0; } }
        if (ms >= nb) { ppm(ms); nb = ms + jedes; }
        { static const char *z; static int an; if (!an) { an = 1; z = getenv("SETZE"); } while (z && *z && (u32)atoi(z) <= ms) { unsigned m, o, v; if (sscanf(z, "%u:%x:%x", &m, &o, &v) == 3) w32(o, v); z = strchr(z, ','); if (z) z++; } }     /* Pruefhilfe: Speicherworte setzen (ms:adresse:wert) */
        while (t && *t && (u32)atoi(t) <= ms) { const char *q = strchr(t, ':'); long s = strtol(q + 1, (char **)&q, 0); hw_taste((int)(s & 0x1FF), !(s & 0x1000), 0); t = *q == ',' ? q + 1 : 0; }
        { static const char *z; static int an; static u32 hk[8], hm, l; if (!an) { an = 1; z = getenv("HID"); }      /* USB-Tastatur: "ms:Nummer:an,...", ab 0xE0 Umschalttasten */
          while (z && *z && (u32)atoi(z) <= ms) { unsigned m, k, a; if (sscanf(z, "%u:%x:%u", &m, &k, &a) == 3) { u32 *p = k >= 0xE0 ? &hm : &hk[k >> 5 & 7], b = 1u << (k & 31); *p = a ? *p | b : *p & ~b; } z = strchr(z, ','); if (z) z++; }
          if (getenv("HID") && ms - l >= 8) l = ms, tastatur(1, hk, hm); }
        { static const char *z; static int an; if (!an) { an = 1; z = getenv("NAME"); } while (z && *z && (u32)atoi(z) <= ms) { int m, w; if (sscanf(z, "%d:%d", &m, &w) == 2 && spiel_name_offen()) spiel_name(w); z = strchr(z, ','); if (z) z++; } }      /* Namensfeld: ms:was, s. spiel_name */
        while (mt && *mt && (u32)atoi(mt) <= ms) { int z, x, y, k; if (sscanf(mt, "%d:%d:%d:%d", &z, &x, &y, &k) == 4) { maus_dx = x - (int)r32(D(0x485AD8)); maus_dy = y - (int)r32(D(0x485ADC)); maus_k = k; } mt = strchr(mt, ','); if (mt) mt++; } }
aus: ppm(plat_us() / 1000); printf("n=%llu ip=%x gelesen=%llu\n", (unsigned long long)cpu.n, (unsigned)cpu.ip, (unsigned long long)gelesen);
#ifdef ANALYSE
    { extern u32 an_n[], an_sch[], an_ung[], an_seg[], an_pat[], an_df[]; snprintf(w, sizeof w, "%s/analyse.txt", aus); FILE *q = fopen(w, "w"); for (u32 i = 0; i < N_IP; i++) if (an_n[i] || an_pat[i]) { In d; dec(&d, LO + i); fprintf(q, "%x %u %u %x %u %u %d %02x %d %u\n", LO + i, an_n[i], an_sch[i], an_seg[i], an_pat[i], an_df[i], d.esc, d.op, d.reg, an_ung[i]); } fclose(q); }
#endif
    { u32 a = 0; for (u32 i = 0x9F000; i < LO; i += 4) if (i - 0xA0000 >= 0x10000 && r32(i)) { if (!a) a = i; } else if (a && !r32(i) && !r32(i + 4096)) { printf("belegt %x-%x\n", a, i); a = 0; } }
    if (prof) for (u32 i = 0; i < N_IP >> 4; i++) if (wo[i] > 5) printf("P %x %u\n", (unsigned)(LO + (i << 4)), (unsigned)wo[i]); return 0; }
