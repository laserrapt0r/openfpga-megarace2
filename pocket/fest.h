/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fest.h - Messbau (-DFEST, mit -DMESSEN -DDEMO -DKNOEPFE -DOHNE_VORLESEN): Im Rennen steht die Uhr des Spiels, solange es rechnet, und laeuft nur, wenn es auf den Bildtakt
 * wartet. So sieht jede Fassung des Uebersetzers dieselbe Fahrt, Bild fuer Bild, und ihre Rechenzeiten sind direkt vergleichbar. Je Bild eine Zeile:
 * F Nummer verlangter Abstand (us), Rechenzeit (us), Vorrat (us), neue Bloecke, Pruefwert der Fahrt. Nach fest.txt (Zahl der Bilder, sonst FEST) ist Schluss */
u32 f_an; static u32 f_uhr, f_n, f_bis, f_start, f_film, f_ende, f_bl, f_filme, f_pruef; static struct { u32 soll, zeit, film, bl, pruef; } f_z[4096];
#define F_WARTET (cpu.ip - 0x412149 < 8 && r32(D(0x485986)) < r32(D(0x4A3728)))
u32 plat_us(void){ return f_an ? f_uhr : of_time_us(); }
#ifdef KARTE                                /* dazu, welcher x86-Block wo uebersetzt liegt */
static void f_karte(u32 c, u32 ip){ printf("K %x %x\n", (unsigned)c, (unsigned)ip); }
#endif
static void fest_aus(void){
#ifdef KARTE
    printf("Gast %x\n", (unsigned)gm); jit_karte(f_karte);
#endif
     for (u32 i = 0; i < f_n; i++) printf("F %u %u %u %u %u %x\n", (unsigned)i, (unsigned)f_z[i].soll, (unsigned)f_z[i].zeit, (unsigned)f_z[i].film, (unsigned)f_z[i].bl, (unsigned)f_z[i].pruef); fflush(stdout); exit(0); }
/* vor jedem Durchgang des Hauptlaufs; Rueckgabe 1: noch nichts vom Spiel laufen lassen, erst der Vorrat */
static int fest(void){
    static u32 letzt, ruhe; if (!f_an) { if (!F_WARTET) return 0; FILE *f = fopen("fest.txt", "rb"); char b[20] = ""; if (f) { b[fread(b, 1, 19, f)] = 0; fclose(f); } f_bis = b[0] ? (u32)atoi(b) : FEST;
        u32 d = 0x400000 - r32(D(0x485986)); w32(D(0x485986), 0x400000); w32(D(0x4A3724), r32(D(0x4A3724)) + d); w32(D(0x4A3728), r32(D(0x4A3728)) + d); f_uhr = 30000000; f_an = 1; while (jit_voraus(1000000)) {} jit_spuelen(); jit_vor_n = 0; f_ende = of_time_us(); f_filme = vorab_z.bilder; }
    u32 t = of_time_us();
    int w = F_WARTET; if (!w && ruhe && r32(D(0x485986)) < r32(D(0x4A3728))) return 0;      /* mitten in der Unterbrechung */
    if (w) { if (!ruhe) { ruhe = 1; if (f_start && f_n < 4096) { f_z[f_n].soll = r32(D(0x4A37D0)) * 625 / 32; f_z[f_n].zeit = t - f_start; f_z[f_n].bl = jit_bloecke - f_bl; f_pruef = f_pruef * 31 + r32(D(0x4781BD)); f_pruef = f_pruef * 31 + r32(D(0x4A37D0)); f_z[f_n].pruef = f_pruef; } f_filme = vorab_z.bilder; f_film = t; }
        letzt = t; if (vorab_z.bilder - f_filme < 2 && vorab_schritt(0)) return 1;
        if (f_film) { if (f_start && f_n < 4096) f_z[f_n++].film = of_time_us() - f_film; f_film = 0; if (f_n >= f_bis) fest_aus(); }
        f_uhr += 2500; }
    else { if (ruhe) { ruhe = 0; f_start = t; f_bl = jit_bloecke; } if (wartet_nur(cpu.ip)) f_uhr += 1000; else if (t - letzt > 700000) f_uhr += 500; }
    return 0; }
