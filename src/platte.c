/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "platte.h"
#include "dos.h"
#include <stdlib.h>
static u32 l32(const u8 *p){ return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; } static u32 l16(const u8 *p){ return p[0] | (u32)p[1] << 8; }
static char gross(char c){ return c >= 'a' && c <= 'z' ? (char)(c - 32) : c == '/' ? '\\' : c; }
/* Verzeichnis: alle Dateien beider Laufwerke mit Pfad in Grossbuchstaben, sortiert nach Streuwert */
#define N_VZ 2048
static struct { u32 h, ab, gr, gep; const char *n; u8 was, art; } vz[N_VZ]; static int n_vz;
static char namen[N_VZ * 28]; static u32 n_namen;
static u32 streu(const char *n){ u32 h = 5381; for (; *n; n++) h = h * 33 ^ (u8)*n; return h; }
static void eintrag(int was, const char *n, u32 ab, u32 gr, u32 gep, int art){ u32 l = (u32)strlen(n) + 1; if (n_vz >= N_VZ || n_namen + l > sizeof namen) return; char *z = namen + n_namen; n_namen += l; for (u32 i = 0; i < l; i++) z[i] = gross(n[i]);
    vz[n_vz].n = z; vz[n_vz].h = streu(z); vz[n_vz].was = (u8)was; vz[n_vz].ab = ab; vz[n_vz].gr = gr; vz[n_vz].gep = gep; vz[n_vz++].art = (u8)art; }
static int finde(int was, const char *n){ u32 h = streu(n); for (int i = 0; i < n_vz; i++) if (vz[i].h == h && vz[i].was == was && !strcmp(vz[i].n, n)) return i; return -1; }
/* ---- ISO 9660 */
static int iso_ordner(const char *pfad, u32 sektor, u32 laenge, int tiefe){
    if (tiefe > 6 || laenge > 1 << 20) return 0; u8 *b = malloc(laenge); if (!b) return 0; int ok = roh_lesen(ABBILD, sektor * 2048, b, laenge);
    for (u32 p = 0; ok && p + 34 < laenge; ) { u32 l = b[p]; if (!l) { p = (p | 2047) + 1; continue; } if (p + l > laenge) break; u32 nl = b[p + 32]; const u8 *q = b + p + 33;
        if (nl > 1 || *q > 1) { char n[96]; u32 k = 0; for (const char *s = pfad; *s; s++) n[k++] = *s; for (u32 i = 0; i < nl && q[i] != ';' && k < 94; i++) n[k++] = (char)q[i]; if (k && n[k - 1] == '.') k--; n[k] = 0;
            if (b[p + 25] & 2) { n[k++] = '\\'; n[k] = 0; ok = iso_ordner(n, l32(b + p + 2), l32(b + p + 10), tiefe + 1); } else eintrag(ABBILD, n, l32(b + p + 2) * 2048, l32(b + p + 10), 0, 0); } p += l; }
    free(b); return ok; }
static int iso_start(void){ u8 s[2048]; if (!roh_lesen(ABBILD, 16 * 2048, s, 2048) || memcmp(s + 1, "CD001", 5)) return 0; return iso_ordner("", l32(s + 158), l32(s + 166), 0); }
/* ---- ZIP: nur unkomprimiert und Deflate. Der Ordner, in dem die passende M.EXE liegt, ist C:\ */
static int m_passt(u32 g){ return g == 1112031 || g == 1110335 || g == 1112015; }      /* M.EXE deutsch, englisch, franzoesisch */
static int zip_start(void){
    u32 g = roh_groesse(ARCHIV), k = g < 65557 ? g : 65557; u8 *b = malloc(k); if (!b) return 0; int e = -1; if (k > 22 && roh_lesen(ARCHIV, g - k, b, k)) for (int i = (int)k - 22; i >= 0; i--) if (l32(b + i) == 0x06054B50) { e = i; break; }
    if (e < 0) { free(b); return 0; } u32 n = l16(b + e + 10), l = l32(b + e + 12), ab = l32(b + e + 16); free(b); if (l > 1 << 21 || !(b = malloc(l + 1))) return 0; if (!roh_lesen(ARCHIV, ab, b, l)) { free(b); return 0; }
    static char w[160]; u32 wl = 999; for (int lauf = 0; lauf < 2; lauf++) { u32 p = 0; for (u32 i = 0; i < n && p + 46 <= l && l32(b + p) == 0x02014B50; i++) { u32 nl = l16(b + p + 28), art = l16(b + p + 10), gr = l32(b + p + 24); char t[160]; u32 m = nl < 159 ? nl : 159; for (u32 j = 0; j < m; j++) t[j] = gross((char)b[p + 46 + j]); t[m] = 0;
            if (!lauf) { if (m_passt(gr) && m >= 5 && !strcmp(t + m - 5, "M.EXE") && (m == 5 || t[m - 6] == '\\') && m - 5 < wl) { wl = m - 5; memcpy(w, t, wl); w[wl] = 0; } }
            else if (m > wl && !memcmp(t, w, wl) && t[m - 1] != '\\' && (art == 0 || art == 8)) { const char *r = t + wl; if (memcmp(r, "DOSBOX", 6) && memcmp(r, "__", 2) && memcmp(r, "TMP\\", 4)) eintrag(ARCHIV, r, l32(b + p + 42), gr, l32(b + p + 20), (int)art); }
            p += 46 + nl + l16(b + p + 30) + l16(b + p + 32); } if (wl == 999) break; }
    free(b); return 1; }
/* Deflate nach RFC 1951 */
typedef struct { const u8 *q, *e; u32 b; int n; } Bit;
typedef struct { u16 z[16], s[288]; u16 kurz[512]; } Huff;    /* kurz: 9 Bit im Voraus: Zeichen << 4 | Laenge */
static u32 bits(Bit *b, int n){ while (b->n < n) { b->b |= (u32)(b->q < b->e ? *b->q++ : 0) << b->n; b->n += 8; } u32 v = b->b & ((1u << n) - 1); b->b >>= n; b->n -= n; return v; }
static void huff(Huff *h, const u8 *l, int n){ u16 o[16]; memset(h->z, 0, sizeof h->z); memset(h->kurz, 0, sizeof h->kurz); for (int i = 0; i < n; i++) h->z[l[i]]++; h->z[0] = 0; o[1] = 0; for (int i = 1; i < 15; i++) o[i + 1] = (u16)(o[i] + h->z[i]); for (int i = 0; i < n; i++) if (l[i]) h->s[o[l[i]]++] = (u16)i;
    u32 c = 0, k = 0; for (int i = 1; i <= 9; i++, c <<= 1) for (int j = 0; j < h->z[i]; j++, c++, k++) { u32 r = 0; for (int b = 0; b < i; b++) r |= (c >> b & 1) << (i - 1 - b); for (; r < 512; r += 1u << i) h->kurz[r] = (u16)(h->s[k] << 4 | i); } }
static int zeichen(Bit *b, const Huff *h){ while (b->n < 15) { b->b |= (u32)(b->q < b->e ? *b->q++ : 0) << b->n; b->n += 8; } u32 k = h->kurz[b->b & 511]; if (k) { b->b >>= k & 15; b->n -= (int)(k & 15); return (int)(k >> 4); }
    int c = 0, e = 0, i = 0; for (int l = 1; l < 16; l++) { c |= (int)(b->b & 1); b->b >>= 1; b->n--; int z = h->z[l]; if (c - e < z) return h->s[i + c - e]; i += z; e = (e + z) << 1; c <<= 1; } return -1; }
static int auspacken(const u8 *q, u32 n, u8 *z, u32 g){
    static const u16 LB[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 }, DB[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const u8 LE[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 }, F[] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 }; static Huff hl, hd; Bit b = { q, q + n, 0, 0 }; u32 o = 0; int ende;
    do { ende = (int)bits(&b, 1); int art = (int)bits(&b, 2); u8 l[320];
        if (!art) { b.b = 0; b.q -= b.n >> 3; b.n = 0; if (b.e - b.q < 4) return 0; u32 k = l16(b.q); b.q += 4; if (k > (u32)(b.e - b.q) || o + k > g) return 0; memcpy(z + o, b.q, k); b.q += k; o += k; continue; }
        if (art == 3) return 0; int nl = 288, nd = 30;
        if (art == 1) { for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; memset(l + 288, 5, 30); }
        else { nl = (int)bits(&b, 5) + 257; nd = (int)bits(&b, 5) + 1; int nc = (int)bits(&b, 4) + 4; u8 c[19] = { 0 }; for (int i = 0; i < nc; i++) c[F[i]] = (u8)bits(&b, 3); huff(&hl, c, 19); if (nl > 286 || nd > 30) return 0;
            for (int i = 0; i < nl + nd; ) { int s = zeichen(&b, &hl); if (s < 0) return 0; if (s < 16) { l[i++] = (u8)s; continue; } u8 v = 0; int k; if (s == 16) { if (!i) return 0; v = l[i - 1]; k = 3 + (int)bits(&b, 2); } else k = s == 17 ? 3 + (int)bits(&b, 3) : 11 + (int)bits(&b, 7); if (i + k > nl + nd) return 0; while (k--) l[i++] = v; } }
        huff(&hl, l, nl); huff(&hd, l + nl, nd);
        for (;;) { int s = zeichen(&b, &hl); if (s < 0) return 0; if (s < 256) { if (o >= g) return 0; z[o++] = (u8)s; continue; } if (s == 256) break; s -= 257; if (s > 28) return 0; u32 k = LB[s] + bits(&b, LE[s]); int d = zeichen(&b, &hd); if (d < 0 || d > 29) return 0;
            u32 w = DB[d] + bits(&b, d < 2 ? 0 : (d >> 1) - 1); if (w > o || o + k > g) return 0; for (; k; k--, o++) z[o] = z[o - w]; }
    } while (!ende); return o == g; }
/* Datei i nach ziel entpacken (vz[i].gr + 1 Byte) oder, bei 0, in eigenen Speicher */
static u8 *entnehmen(int i, u8 *ziel){ u8 k[30]; u32 g = vz[i].gr; u8 *z = ziel ? ziel : malloc(g + 1); if (!z || !roh_lesen(ARCHIV, vz[i].ab, k, 30) || l32(k) != 0x04034B50) { if (!ziel) free(z); return 0; } u32 ab = vz[i].ab + 30 + l16(k + 26) + l16(k + 28);
    if (!vz[i].art) { if (roh_lesen(ARCHIV, ab, z, g)) return z; if (!ziel) free(z); return 0; }
    u8 *q = malloc(vz[i].gep + 1); int ok = q && roh_lesen(ARCHIV, ab, q, vz[i].gep) && auspacken(q, vz[i].gep, z, g); free(q); if (ok) return z; if (!ziel) free(z); plat_log("ZIP-Eintrag kaputt: %s\n", vz[i].n); return 0; }
/* ---- Dateivorrat: Im Menue oeffnet das Spiel dieselben Dateien immer wieder (bei jedem Punkt unter dem Mauszeiger). Lesen und Entpacken dauert jedes Mal
 * mehrere Bilder lang. Entpacktes bleibt deshalb in Bildpuffern liegen, die der Streckenfilm gerade nicht braucht; braucht er sie, wird alles geraeumt */
#define N_DV 48
#define DV_AB 16384u                                /* kleinere Dateien lohnen den Puffer nicht */
static struct { u8 *p; int i, auf; u32 zuletzt; } vorrat[N_DV]; static u32 vorrat_z;
static void dv_raus(int k){ vorab_rueckgabe(vorrat[k].p, vz[vorrat[k].i].gr + 1); vorrat[k].p = 0; }
static u8 *dv_holen(int i){
    int k, frei = -1; for (k = 0; k < N_DV; k++) if (!vorrat[k].p) frei = k; else if (vorrat[k].i == i) {
#ifdef VORRAT_PRUEF                         /* Pruefbau: Ist der Inhalt noch der aus dem Archiv? */
        { static u32 n, f; u8 *q = entnehmen(i, 0); n++; if (!q || memcmp(q, vorrat[k].p, vz[i].gr)) f++; free(q); plat_log("DATEIVORRAT %u geprueft, %u falsch\n", (unsigned)n, (unsigned)f); }
#endif
        vorrat[k].auf++; vorrat[k].zuletzt = ++vorrat_z; return vorrat[k].p; }
    if (vz[i].gr < DV_AB) return entnehmen(i, 0); u8 *z = 0;
    while (frei < 0 || !(z = vorab_leihen(vz[i].gr + 1))) { int a = -1; for (k = 0; k < N_DV; k++) if (vorrat[k].p && !vorrat[k].auf && (a < 0 || vorrat[k].zuletzt < vorrat[a].zuletzt)) a = k; if (a < 0) return entnehmen(i, 0); dv_raus(a); frei = a; }
    if (!entnehmen(i, z)) { vorab_rueckgabe(z, vz[i].gr + 1); return 0; } vorrat[frei].p = z; vorrat[frei].i = i; vorrat[frei].auf = 1; vorrat[frei].zuletzt = ++vorrat_z; return z; }
static void dv_zu(u8 *p){ for (int k = 0; k < N_DV; k++) if (vorrat[k].p && vorrat[k].p == p) { vorrat[k].auf--; return; } free(p); }
/* ---- geschriebene Dateien */
#define N_RAM 24
static struct { char n[48]; u8 *p; u32 l, platz; } ram[N_RAM];
static int ram_finde(const char *n){ for (int i = 0; i < N_RAM; i++) if (ram[i].n[0] && !strcmp(ram[i].n, n)) return i; return -1; }
static int ram_neu(const char *n){ int i = ram_finde(n); if (i < 0) { for (i = 0; i < N_RAM && ram[i].n[0]; i++) ; if (i == N_RAM) return -1; strncpy(ram[i].n, n, 47); } ram[i].l = 0; return i; }
/* ---- offene Dateien. KOPIE: TRACK.TMP ist fuer das Spiel eine Abschrift der Strecke auf der Festplatte. Geschrieben wird nichts, gelesen gleich aus dem Abbild */
enum { FREI, SPEICHER, CD, RAM, KOPIE };
#define N_AUF 24
static struct { u8 art, neu; int i; u8 *p; u32 l, pos, ab; } f[N_AUF]; static u32 strecke_ab, strecke_l; static int kopiert;
static void pfad(char *z, const char *n, int *cd){ if (n[0] && n[1] == ':') { *cd = (n[0] | 32) == 'd'; n += 2; } else *cd = 0; int k = 0; while (*n == '\\' || *n == '/') n++; while (*n && k < 95) { if (n[0] == '.' && (n[1] == '\\' || n[1] == '/')) { n += 2; continue; } z[k++] = gross(*n++); } z[k] = 0; }
int plat_auf(const char *name, int art){
    char n[96]; int cd, h = 0; pfad(n, name, &cd); while (h < N_AUF && f[h].art) h++; if (h == N_AUF || !*n) return -1; memset(&f[h], 0, sizeof f[h]);
    if (cd) { int i = finde(ABBILD, n); if (i < 0 || art == 2) return -1; f[h].art = CD; f[h].ab = vz[i].ab; f[h].l = vz[i].gr; if (!memcmp(n, "TRACK", 5) && strstr(n, ".UBB")) { strecke_ab = vz[i].ab; strecke_l = vz[i].gr; } goto da; }
    if (!strcmp(n, "TRACK.TMP")) { if (art != 2 && !strecke_l) return -1; f[h].art = KOPIE; f[h].ab = strecke_ab; f[h].l = strecke_l; if (art == 2) { f[h].neu = 1; kopiert++; } goto da; }
    if (!strcmp(n, "TEXTE\\GAME.SAV")) sichern_nachholen();
    int i = art == 2 ? ram_neu(n) : ram_finde(n); if (i >= 0) { f[h].art = RAM; f[h].i = i; f[h].neu = art == 2; goto da; } if (art == 2) return -1;
    i = finde(ARCHIV, n); if (i < 0) return -1;
    if (!strcmp(n, "DIG.INI")) { static const char T[] = "DEVICE Sound Blaster 16\r\nDRIVER SB16.DIG\r\nIO_ADDR 220h\r\nIRQ -1\r\nDMA_8_BIT -1\r\nDMA_16_BIT -1\r\n"; if (!(f[h].p = malloc(sizeof T))) return -1; memcpy(f[h].p, T, sizeof T); f[h].l = sizeof T - 1; f[h].i = i; f[h].art = SPEICHER; goto da; }      /* welche Soundkarte eingestellt ist, haengt sonst von der Sprachfassung ab */
    f[h].p = dv_holen(i); if (!f[h].p) return -1; f[h].l = vz[i].gr; f[h].i = i; f[h].art = SPEICHER;
da: plat_log("[%u ms] auf %s%s%s\n", (unsigned)(plat_us() / 1000), cd ? "D:" : "", n, art == 2 ? " (neu)" : ""); return h; }
void plat_zu(int h){ if (f[h].art == SPEICHER) dv_zu(f[h].p); if (f[h].art == KOPIE && f[h].neu) kopiert--; int s = f[h].art == RAM && f[h].neu; f[h].art = FREI; if (s && !strstr(ram[f[h].i].n, ".TMP")) geschrieben(); }
static u32 laenge(int h){ return f[h].art == RAM ? ram[f[h].i].l : f[h].l; }
u32 cd_stelle, cd_anfang, cd_ende;
s32 plat_lesen(int h, void *p, u32 n){
    u32 l = laenge(h), pos = f[h].pos; if (pos >= l) return 0; if (n > l - pos) n = l - pos;
    switch (f[h].art) { case SPEICHER: memcpy(p, f[h].p + pos, n); break; case RAM: memcpy(p, ram[f[h].i].p + pos, n); break;
    case CD: if (kopiert && f[h].ab == strecke_ab) break;       /* dieser Inhalt ginge nur in die Abschrift */
        /* fallthrough */
    default: if (!vorab_liefern(f[h].ab + pos, p, n) && !roh_lesen(ABBILD, f[h].ab + pos, p, n)) return -1; cd_stelle = f[h].ab + pos + n; cd_anfang = f[h].ab; cd_ende = f[h].ab + l; } f[h].pos = pos + n; return (s32)n; }
/* offene Datei aus dem Vorrat in eigenen Speicher umziehen */
static int eigen(int h){ for (int k = 0; k < N_DV; k++) if (vorrat[k].p && vorrat[k].p == f[h].p) { u8 *q = malloc(f[h].l + 1); if (!q) return 0; memcpy(q, f[h].p, f[h].l); vorrat[k].auf--; f[h].p = q; } return 1; }
/* der Streckenfilm braucht die Puffer: 1 = alles geraeumt */
int platte_raeumen(void){ for (int h = 0; h < N_AUF; h++) if (f[h].art == SPEICHER && !eigen(h)) return 0; for (int k = 0; k < N_DV; k++) if (vorrat[k].p) dv_raus(k); return 1; }
s32 plat_schreiben(int h, const void *p, u32 n){
    if (f[h].art == KOPIE) { if (!f[h].neu) { f[h].neu = 1; kopiert++; } f[h].pos += n; return (s32)n; }
    if (f[h].art == SPEICHER) { if (!eigen(h)) return -1; int j = ram_neu(vz[f[h].i].n); if (j < 0) return -1; free(ram[j].p); ram[j].p = f[h].p; ram[j].l = ram[j].platz = f[h].l; f[h].art = RAM; f[h].i = j; f[h].p = 0; }     /* Einstellungen: ab jetzt gilt die geaenderte Fassung */
    if (f[h].art != RAM) return -1; int i = f[h].i; u32 e = f[h].pos + n; if (e > ram[i].platz) { u32 g = e + e / 2 + 256; if (g > 1 << 20) return -1; u8 *q = realloc(ram[i].p, g); if (!q) return -1; ram[i].p = q; ram[i].platz = g; }
    if (f[h].pos > ram[i].l) memset(ram[i].p + ram[i].l, 0, f[h].pos - ram[i].l); memcpy(ram[i].p + f[h].pos, p, n); f[h].pos = e; if (e > ram[i].l) ram[i].l = e; f[h].neu = 1; return (s32)n; }
s32 plat_platz(int h, s32 o, int von){ s32 p = o + (s32)(von == 1 ? f[h].pos : von == 2 ? laenge(h) : 0); if (p < 0) return -1; f[h].pos = (u32)p; return p; }
int plat_weg(const char *name){ char n[96]; int cd; pfad(n, name, &cd); int i = cd ? -1 : ram_finde(n); if (i < 0) return !strcmp(n, "TRACK.TMP") ? 0 : -1; free(ram[i].p); memset(&ram[i], 0, sizeof ram[i]); return 0; }
int platte_start(void){ n_vz = 0; n_namen = 0; if (!iso_start() || finde(ABBILD, "TRACK1\\FACTO.UBB") < 0) return 1; if (!zip_start()) return 2; int i = finde(ARCHIV, "M.EXE"); return i < 0 || !m_passt(vz[i].gr) ? 3 : 0; }
u8 *platte_holen(const char *n, u32 *l){ int i = finde(ARCHIV, n); if (i < 0) return 0; *l = vz[i].gr; return entnehmen(i, 0); }
/* je Datei: Laenge, Name (48), Inhalt. Geladen wird nur, was das Spiel nicht schon selbst geschrieben hat */
u32 platte_sichern(u8 *z, u32 platz){ u32 k = 0; for (int i = 0; i < N_RAM; i++) if (ram[i].n[0] && !strstr(ram[i].n, ".TMP") && k + 52 + ram[i].l <= platz) { memcpy(z + k, &ram[i].l, 4); memcpy(z + k + 4, ram[i].n, 48); memcpy(z + k + 52, ram[i].p, ram[i].l); k += (52 + ram[i].l + 3) & ~3u; } return k; }
void platte_laden(const u8 *q, u32 n){ u32 k = 0; while (k + 52 <= n) { u32 l; memcpy(&l, q + k, 4); char t[48]; memcpy(t, q + k + 4, 48); t[47] = 0; if (l > n - k - 52 || !t[0]) return; if (ram_finde(t) >= 0) { k += (52 + l + 3) & ~3u; continue; } int i = ram_neu(t); if (i < 0) return; if (l > ram[i].platz) { free(ram[i].p); ram[i].p = malloc(l); ram[i].platz = l; } if (!ram[i].p) { ram[i].n[0] = 0; return; } memcpy(ram[i].p, q + k + 52, l); ram[i].l = l; k += (52 + l + 3) & ~3u; } }
/* Erster Start: die sparsame Grafikstufe des Spiels voreinstellen (Setup > Grafikausschnitt > Niedrig). Sobald das Spiel seine
 * Einstellungen selbst schreibt, gelten die. Geaendert werden nur einzelne Werte in den Einstellungsdateien des Nutzers, im Speicher */
static u8 *haken_bei(u8 *b, u32 l, const char *n){ u32 m = (u32)strlen(n); for (u32 i = 0; i + m < l; i++) if (!memcmp(b + i, n, m)) { i += m; for (int z = 0; z < 3; z++) { while (i < l && b[i] != '\n') i++; i++; } return i < l ? b + i : 0; } return 0; }      /* Knopf im Setup: auf Name, x und y folgt der Zustand (2 = angekreuzt) */
void platte_vorgabe(void){ static const char N[] = "TEXTE\\GAME.CFG"; if (ram_finde(N) >= 0) return; u32 l; u8 *b = platte_holen(N, &l); if (!b) return; if (l != 113 || (b[0] != 90 && b[0] != 68) || b[0x31] != 2 || b[0x4D]) { free(b); return; }
    b[0] = 68; b[0x31] = 1; b[0x4D] = 1; int i = ram_neu(N); if (i < 0) { free(b); return; } free(ram[i].p); ram[i].p = b; ram[i].l = ram[i].platz = l;
    i = finde(ARCHIV, "M.EXE"); if (i < 0) return; const char *O = vz[i].gr == 1112031 ? "TEXTE\\OPT.ALL" : vz[i].gr == 1112015 ? "TEXTE\\OPT.FRA" : "TEXTE\\OPT.USA"; b = platte_holen(O, &l); if (!b) return;
    u8 *hoch = haken_bei(b, l, "opt2\r\n"), *tief = haken_bei(b, l, "opt4\r\n"); if (!hoch || !tief || *hoch != '2' || *tief != '1' || (i = ram_neu(O)) < 0) { free(b); return; }      /* dazu die Haekchen im Setup */
    *hoch = '1'; *tief = '2'; free(ram[i].p); ram[i].p = b; ram[i].l = ram[i].platz = l; }
