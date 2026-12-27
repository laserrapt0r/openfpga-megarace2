/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pruefbau: jeder Block laeuft erst im Interpreter, dann uebersetzt; Register, x87 und geschriebener Speicher muessen gleich sein */
#define N_SPUR 700
static struct { u32 a; u8 alt[8]; } plog[60000]; static u32 n_log; static int log_an;
void log_w(u32 a){ if (log_an && n_log < 60000 && a + 8 <= GAST_ALLES) { plog[n_log].a = a; memcpy(plog[n_log++].alt, gm + a, 8); } }
static Cpu spur[N_SPUR + 1]; static u32 spur_log[N_SPUR + 1], p_bl, p_vgl, p_feh;
static int gefahr(u32 ip){ In d; dec(&d, ip); if (d.esc) return d.op == 0x0B; int o = d.op; return (o >= 0xE4 && o <= 0xE7) || (o >= 0xEC && o <= 0xEF) || o == 0xCD || o == 0xF4 || o == 0xCF || o == 0x9D || o == 0x8E || o == 7 || o == 0x1F; }
static void zurueck(u32 bis){ while (n_log > bis) { n_log--; memcpy(gm + plog[n_log].a, plog[n_log].alt, 8); } }
static int pruefe(u32 c){                                /* 1 = Block ist erledigt */
    if (gefahr(cpu.ip)) return 0;
#ifdef PRUEF_AB                              /* erst ab so vielen Millisekunden vergleichen: bis dahin volles Tempo */
    if (plat_us() / 1000 < PRUEF_AB) return 0;
#endif
    { static u8 oft[N_IP]; static u32 stich; u8 *q = &oft[cpu.ip - LO]; if (*q < 24) ++*q; else if (++stich % 61) return 0; }
    static u8 lang[N_IP / 8 + 1]; u32 b0 = cpu.ip - LO; int grenz = lang[b0 >> 3] >> (b0 & 7) & 1 ? N_SPUR : 60;      /* nur Bloecke mit Kopierleitern brauchen mehr */
    Cpu vor = cpu; int m = 0; n_log = 0; log_an = 1; spur[0] = cpu; spur_log[0] = 0;
    while (m < grenz && cpu.ip - LO < N_IP && !(m && gefahr(cpu.ip))) { cpu_step(); m++; spur[m] = cpu; spur_log[m] = n_log; } u32 nl = n_log; zurueck(0); log_an = 0; cpu = vor; blk_zahl = 0;
    if (nl >= 60000) return 0; ((void (*)(u32))st_enter)(c); p_bl++; int n = (int)blk_zahl; if (n > m) { lang[b0 >> 3] |= (u8)(1u << (b0 & 7)); return 1; } Cpu j = cpu;      /* enthielt einen Dienst: Ergebnis der Uebersetzung gilt */
    static u8 js[60000][8]; u32 k = spur_log[n]; for (u32 i = 0; i < k; i++) memcpy(js[i], gm + plog[i].a, 8);
    u32 f = jit_leben(j.ip), d = 0; { In x; dec(&x, spur[n > 0 ? n - 1 : 0].ip); if (!x.esc && x.op == 0xFF) f = 0; } const Cpu *s = &spur[n]; static char w[300]; int o = 0; p_vgl++;
#define V(name, x, y) if ((x) != (y)) { d = 1; if (o < 240) o += sprintf(w + o, " %s %x/%x", name, (unsigned)(x), (unsigned)(y)); }
    static const char *const N[] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi" }; for (int i = 0; i < 8; i++) V(N[i], j.r[i], s->r[i]); V("ip", j.ip, s->ip); if (f & FC) V("cf", j.cf, s->cf); if (f & FZ) V("z", !j.res, !s->res); if (f & FS_) V("s", j.res >> 31, s->res >> 31); if (f & FO) V("of", j.of, s->of); V("top", j.top, s->top); V("iff", j.iff, s->iff); V("df", j.df, s->df);
    for (int i = 0; i < 8; i++) { float x = j.st[i], y = s->st[i]; if (x != y && (x == x || y == y)) { float q = x - y, g = x < 0 ? -x : x; if (q < 0) q = -q; if (q > g * 1e-5f) V("st", fb(x), fb(y)) } }
    /* Speicher: Sollwerte durch erneuten Lauf des Interpreters */
    for (u32 i = k; i > 0; i--) memcpy(gm + plog[i - 1].a, plog[i - 1].alt, 8); cpu = vor; for (int i = 0; i < n; i++) cpu_step();
    for (u32 i = 0; i < k; i++) if (memcmp(js[i], gm + plog[i].a, 8)) { u32 x, y; memcpy(&x, js[i], 4); memcpy(&y, gm + plog[i].a, 4); if (x != y) { d = 1; if (o < 240) o += sprintf(w + o, " [%x] %x/%x", (unsigned)plog[i].a, (unsigned)x, (unsigned)y); } }
    if (d && p_feh++ < 60) plat_log("ABWEICHUNG Block %x, %d Befehle:%s\n", (unsigned)vor.ip, n, w);
    cpu.left = vor.left - 20; if (p_bl % 20000 == 0) plat_log("PRUEF %u Bloecke, %u verglichen, %u Abweichungen\n", (unsigned)p_bl, (unsigned)p_vgl, (unsigned)p_feh); return 1; }
