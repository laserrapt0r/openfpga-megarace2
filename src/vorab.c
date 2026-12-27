/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vorab.c - Streckenfilm im Voraus entpacken: Wartet das Spiel im Rennen auf seinen Bildtakt, entpackt seine eigene Routine schon die naechsten Bilder
 * auf Vorrat. Das Spiel entpackt jedes Bild aus dem vorigen, und zwar eines voraus: Das neueste liegt immer unberuehrt in (D(0x494FF8)), dort setzt der
 * Vorrat an. Kommt das Spiel zum naechsten Bild (Haken 10), bekommt es den fertigen Puffer. Das gilt nur, wenn Stelle auf der CD, Ausgangsbild und dessen
 * Inhalt stimmen; sonst wird der Vorrat verworfen, und das Spiel entpackt selbst.
 * Welches Bild folgt, steht in der Streckentabelle des Spiels (0x5D323C, 0x80 Byte je Bild): Nachfolger bei 0x5C, an Weichen (Art 5) dazu bei 0x70 der fuer
 * die andere Spur. Nach einem Sprung liest das Spiel zwei Bloecke, den des Zielbilds und den folgenden. Die Hauptkette folgt an Weichen der momentanen Seitenlage;
 * fuer die naechste Weiche entsteht daneben eine kurze Kette fuer den anderen Weg. Waehlt das Spiel ihn, wird sie zur Hauptkette.
 * Bleibt der Wagen haengen, setzt ihn das Spiel um einige Bilder zurueck. Der Film kommt dann gleich wieder an der Kette vorbei: Sie wird beiseite gelegt und an die
 * neue angehaengt, sobald diese dort anlangt.
 * Faehrt das Rennen schneller, als der Entpacker nachkommt, ist der Vorrat irgendwann leer. Dann traefe jeder Sprung im Film (Weiche, Ziellinie) das Spiel ungeschuetzt: zwei Bilder entpacken,
 * dazu eine neue Stelle auf der Karte. Darum liegen zu jedem Sprungziel der Strecke die ersten Z_L Bilder dauernd bereit (Ketten ab K[2]).
 * Faehrt der Wagen langsam oder hat er sich gedreht, zeigt das Spiel statt des laufenden Films einzelne Standbilder: Zu jedem Bild der Strecke nennt die Tabelle bei 0x08 eines nach vorn und
 * bei 0x0A eines nach hinten, etwa alle 16 Bilder wechseln sie. Die um die Stelle des Wagens herum liegen als mitwandernde Ziele (WENDE) bereit */
#include <string.h>
#include <stddef.h>
#include "dos.h"
#include "platte.h"
#include "jit.h"
#define P_N (VOR_N + 3)
#define ENTPACKER 0x4154D0u
struct ort { u32 puffer, ab, f, c; };                            /* Ende einer Kette: Puffer, Stelle dahinter, Nummer des Blocks und des Bildes, zu dem er gehoert */
struct eintrag { int p, b, n, ganz; u32 a, quelle, ab, ende, sq, sz; struct ort o; };        /* Puffer; erste Seite und Seitenzahl des Blocks; Einstiegsbild; seine Adresse; Ausgangsbild; Stelle auf der CD; Stichproben aus Ausgangsbild und Ergebnis */
struct kette { u8 i[VOR_N]; int kopf, zahl, gut; struct ort o; };
#ifndef N_ZIEL
#define N_ZIEL 12                           /* Sprungziele */
#endif
#ifndef WENDE
#define WENDE 6                             /* dazu mitwandernde */
#endif
#define Z_W 2                               /* Bilder je mitwanderndem Ziel */
#define Z_L 4
#define Z_WENDE_AB 16                       /* erst so viele Bilder in der Hauptkette, dann mitwandernde Ziele */
#define Z_AB 6                              /* erst so viele Bilder in der Hauptkette, dann fehlende Sprungziele */
static struct eintrag e[VOR_N]; static u8 e_da[VOR_N]; static struct kette K[2 + N_ZIEL + WENDE]; static u32 ziel[2 + N_ZIEL + WENDE]; static int n_ziel, n_fest;      /* ziel: Bildnummer + 1 */
#define N_WEICHEN 8
static struct weiche { struct ort o; u32 ziel, serie; } wl[N_WEICHEN]; static int n_wl; static u32 serie;      /* offene Weichen der Hauptkette; serie: Nummer ihres ersten Eintrags */
static struct { struct kette k, neben; struct weiche wl[N_WEICHEN]; int n_wl; u32 serie; } rest;      /* beiseite gelegt nach einem Ruecksprung */
static int laeuft, l_i, l_k, weg; int vorab_eilig; static u32 cd_a, cd_e;
static u32 nr[P_N]; static u8 belegt[P_N]; u32 bild_zahl, vorab_gehalten; struct vorab_zahlen vorab_z;
static Cpu vc;
static u32 puffer(int i){ return i == 0 ? D(0x4E6FD0) : i == 1 ? PUFFER : i == 2 ? PUFFER3 : VOR_PUFFER + (u32)(i - 3) * VOR_ABSTAND; }
/* Bloecke liegen in Seiten zu 2 KB, gesucht wird reihum */
#define SEITE 2048u
#define N_SEITEN (VOR_BLOECKE / SEITE)
static u8 seite[N_SEITEN]; static u32 s_ab; static int zu_voll;      /* zu_voll: so viele Seiten am Stueck fehlten zuletzt; gilt, bis wieder etwas frei wird */
static void seiten_frei(int ab, int n){ memset(seite + ab, 0, (size_t)n); zu_voll = 0; }
static int platz(int n){ u32 a = s_ab; int l = 0; for (u32 k = 0; k < N_SEITEN + VOR_BL / SEITE; k++, a++) { if (a >= N_SEITEN) a = 0, l = 0; if (seite[a]) { l = 0; continue; } if (++l == n) { s_ab = a + 1; memset(seite + a + 1 - n, 1, (size_t)n); return (int)a + 1 - n; } } zu_voll = n; return -1; }
static void loeschen(int i){ if (!e_da[i]) return; e_da[i] = 0; belegt[e[i].p] = 0; seiten_frei(e[i].b, e[i].n); }
/* Bloecke der zuletzt gezeigten Bilder bleiben liegen, solange Platz ist: Setzt das Spiel den Wagen zurueck, muss es sie nicht noch einmal von der Karte holen */
#define N_ALT 24
static struct { int b, n; u32 a, ab, ende; } alt_b[N_ALT]; static u32 alt_z;
static void alt_weg(int i){ if (alt_b[i].n) seiten_frei(alt_b[i].b, alt_b[i].n); alt_b[i].n = 0; }
static void alt_leeren(void){ for (int i = 0; i < N_ALT; i++) alt_weg(i); }
static int platz_da(int n){ if (zu_voll && n >= zu_voll) return -1; int s = platz(n); for (u32 j = 0; s < 0 && j < N_ALT; j++) { int i = (int)((alt_z + j) % N_ALT); if (alt_b[i].n) alt_weg(i), s = platz(n); } return s; }
static const u8 *alt_block(u32 ab){ for (int i = 0; i < N_ALT; i++) if (alt_b[i].n && alt_b[i].ab == ab) return gm + alt_b[i].a; return 0; }
static void aufheben(int i){ struct eintrag *x = &e[i]; int k = (int)(alt_z++ % N_ALT); alt_weg(k); alt_b[k].b = x->b; alt_b[k].n = x->n; alt_b[k].a = x->a; alt_b[k].ab = x->ab; alt_b[k].ende = x->ende; e_da[i] = 0; belegt[x->p] = 0; }
static struct eintrag *an(struct kette *k, int j){ return &e[k->i[(k->kopf + j) % VOR_N]]; }
static void kette_weg(struct kette *k){ for (int j = 0; j < k->zahl; j++) loeschen(k->i[(k->kopf + j) % VOR_N]); k->zahl = k->kopf = k->gut = 0; if (laeuft && k == &K[l_k]) weg = 1; }
static void leeren(void){ kette_weg(&K[0]); kette_weg(&K[1]); n_wl = 0; }
static void ziele_weg(void){ for (int w = 2; w < 2 + n_ziel; w++) kette_weg(&K[w]); n_ziel = n_fest = 0; }
#ifdef FALSCH_LOG
#define RLOG(t) plat_log("REST " t " %u ms: Zahl %d/%d, Abstand %d, Kette %d, f %u\n", (unsigned)(plat_us() / 1000), rest.k.zahl, K[0].zahl, rest.k.zahl ? (int)(an(&rest.k, 0)->ende - cd_stelle) : 0, rest.k.zahl ? (int)(an(&rest.k, 0)->ab - K[0].o.ab) : 0, (unsigned)r32(D(0x47804E)))
#else
#define RLOG(t) (void)0
#endif
static void rest_weg(void){ if (rest.k.zahl) RLOG("weg"); kette_weg(&rest.k); kette_weg(&rest.neben); rest.n_wl = 0; }
static u32 tab(u32 f, u32 o){ return r32(D(0x5D323C) + (f << 7) + o); }
static int weiche_bei(u32 c){ return (tab(c, 0) & 0x7FFF) == 5; }
static int andere_spur(void){ u32 w = r32(D(0x49CFD0)); return w == 1 || (w != ~0u && (s32)r32(D(0x4A3708)) >= 0); }
static int ziel_kette(u32 n){ for (int w = 2; w < 2 + n_ziel; w++) if (ziel[w] == n + 1) return w; return 0; }
static void ziel_merken(u32 n){ if (n > 4000 || n_ziel == N_ZIEL || ziel_kette(n)) return; int w = 2 + n_ziel++; K[w].zahl = K[w].kopf = 0; K[w].gut = 1; K[w].o = K[0].o; ziel[w] = n + 1; }
/* alle Sprungziele, die von Bild c aus zu erreichen sind: der Streckentabelle folgen, an Weichen beiden Wegen */
static void ziele_suchen(u32 c){
    static u8 war[4096 / 8]; memset(war, 0, sizeof war); u32 offen[32]; int n = 1; offen[0] = c;
    while (n) { c = offen[--n]; while (c <= 4000 && !(war[c >> 3] & 1 << (c & 7))) { war[c >> 3] |= (u8)(1 << (c & 7)); u32 a = tab(c, 0x5C), b = tab(c, 0x70); if (weiche_bei(c) && b != a) { if (b != c + 1) ziel_merken(b); if (n < 32) offen[n++] = b; } if (a != c + 1) ziel_merken(a); c = a; } }
#ifdef FALSCH_LOG
    plat_log("ZIELE %u ms: %d:", (unsigned)(plat_us() / 1000), n_ziel); for (int w = 2; w < 2 + n_ziel; w++) plat_log(" %u", (unsigned)ziel[w] - 1); plat_log("\n");
#endif
}
static u32 probe(u32 a){ u32 h = 1; for (u32 i = 0; i < 112000; i += 1020) h = h * 31 + r32(a + i); return h; }
/* freier Puffer, der am laengsten nicht gezeigt wurde. Liest die Grafikeinheit ihn womoeglich noch, wird gewartet oder (warten = 0) keiner geliefert */
int vorab_puffer(int warten, u32 *a){
    u32 f = r32(D(0x494FF4)), z = r32(D(0x494FF8)), alt = 0; int b = -1; for (int i = 0; i < P_N; i++) { if (belegt[i]) continue; u32 d = nr[i] ? bild_zahl - nr[i] + 1 : ~0u; if (b >= 0 && d <= alt) continue; u32 p = puffer(i); if (p == f || p == z || (bild.offen && (p == bild.s || p == bild.s2)) || (K[0].gut && p == K[0].o.puffer) || p == vorab_gehalten) continue;
        b = i; alt = d; if (d == ~0u) break; }
    if (b < 0) return -1; if (alt <= 2) { if (!warten || !bild_warten) return -1; bild_warten((int)alt - 1); } *a = puffer(b); return b; }
void vorab_frei(u32 a){ for (int i = 0; i < P_N; i++) if (puffer(i) == a) nr[i] = bild_zahl; }        /* a war das zuletzt gezeigte Bild */
int vorab_puffer_da(u32 a){ for (int i = 0; i < P_N; i++) if (puffer(i) == a) return 1; return 0; }
/* Puffer fuer den Dateivorrat (platte.c), von hinten vergeben. Was die Grafikeinheit noch lesen koennte oder das Spiel gerade benutzt, bleibt aussen vor */
#define LEIH_MAX 64
static int geliehen; static int leihzahl(u32 n){ return (int)((n + VOR_ABSTAND - 1) / VOR_ABSTAND); }
u8 *vorab_leihen(u32 n){
    int m = leihzahl(n), l = 0; u32 f = r32(D(0x494FF4)), z = r32(D(0x494FF8)); if (geliehen + m > LEIH_MAX) return 0;
    for (int i = P_N - 1; i > 2; i--) { u32 p = puffer(i); if (belegt[i] || p == f || p == z || (nr[i] && bild_zahl - nr[i] < 4)) { l = 0; continue; } if (++l == m) { memset(belegt + i, 1, (size_t)m); geliehen += m; return gm + p; } } return 0; }
void vorab_rueckgabe(u8 *p, u32 n){ int m = leihzahl(n); memset(belegt + (((u32)(p - gm) - VOR_PUFFER) / VOR_ABSTAND + 3), 0, (size_t)m); geliehen -= m; }
/* Lesen von der CD: Bloecke im Vorrat nicht noch einmal holen */
static int aus(struct eintrag *x, u32 ab, void *z, u32 n){ if (ab < x->ab || ab + n > x->ende) return 0; memcpy(z, gm + x->a + (ab - x->ab), n); return 1; }
int vorab_liefern(u32 ab, void *z, u32 n){
    for (int w = 2; w < 2 + n_ziel; w++) if (K[w].zahl && aus(an(&K[w], 0), ab, z, n)) return 1;
    for (int i = 0; i < N_ALT; i++) if (alt_b[i].n && ab >= alt_b[i].ab && ab + n <= alt_b[i].ende) { memcpy(z, gm + alt_b[i].a + (ab - alt_b[i].ab), n); return 1; }
    return (K[0].zahl && aus(an(&K[0], 0), ab, z, n)) || (K[1].zahl && aus(an(&K[1], 0), ab, z, n)) || (laeuft && aus(&e[l_i], ab, z, n)); }
static int ziel_laenge(int w){ return w < 2 + n_fest ? Z_L : Z_W; }
static int voll(int w){ return w < 2 ? 0 : K[w].zahl >= ziel_laenge(w) || !K[w].gut; }
static int ziele_platz(void){ int n = 0; for (int w = 2; w < 2 + n_ziel; w++) n += K[w].gut || K[w].zahl ? ziel_laenge(w) : 0; return n; }
/* mitwandernde Ziele nachfuehren: Standbilder nach vorn und hinten, hier und eine halbe Standbildweite weiter in beiden Richtungen */
static void wende(void){
#if WENDE
    static u32 vor = ~0u; u32 p = r32(D(0x4A3704)); if (!n_fest || p > 4000 || (p == vor && n_ziel > n_fest)) return; vor = p;
    u32 w[6], a = p, b = p; int n = 0; for (int i = 0; i < 10; i++) { a = tab(a, 0x5C); b = tab(b, 0x58); if (a > 4000) a = p; if (b > 4000) b = p; }
    u32 v = p; for (int i = 0; i < 4 && !weiche_bei(v); i++) { v = tab(v, 0x5C); if (v > 4000) v = p; }
    u32 t[6] = { tab(p, 8) >> 16, tab(v, 8) & 0xFFFF, tab(a, 8) >> 16, tab(a, 8) & 0xFFFF, tab(b, 8) >> 16, tab(b, 8) & 0xFFFF };
    for (int i = 0; i < 6 && n < WENDE; i++) { int da = t[i] > 4000; for (int j = 0; j < n; j++) da |= w[j] == t[i]; if (!da) w[n++] = t[i]; }
    for (int j = 0; j < n; j++) { int s = ziel_kette(w[j]); if (s) continue; s = 0; if (n_ziel < n_fest + WENDE) s = 2 + n_ziel++; else for (int k = 2 + n_fest; k < 2 + n_ziel && !s; k++) { int noch = 0; for (int i = 0; i < n; i++) noch |= ziel[k] == w[i] + 1; if (!noch) s = k; }
        if (!s) break; kette_weg(&K[s]); K[s].zahl = K[s].kopf = 0; K[s].gut = 1; K[s].o = K[0].o; ziel[s] = w[j] + 1; }
#endif
}
/* naechsten Block an Kette w anhaengen; 1 = angefangen, 0 = jetzt nicht */
static int beginnen(int w){
    if (geliehen && !platte_raeumen()) return 0;
    struct kette *k = &K[w]; u32 z, l, kpf[3]; struct ort o = k->o, vor = o; int i = 0, teilt = 0; u32 ziel2 = 0; while (i < VOR_N && e_da[i]) i++; if (i == VOR_N) return 0; int p = vorab_puffer(0, &z); if (p < 0) return 0;
    o.f++; if (o.f != o.c + 1 || (w > 1 && !k->zahl)) {
        u32 c = o.c, n; if (w > 1 && !k->zahl) n = ziel[w] - 1; else if (w && !k->zahl) n = wl[0].ziel; else if (weiche_bei(c)) { int s = andere_spur(); n = tab(c, s ? 0x70 : 0x5C); ziel2 = tab(c, s ? 0x5C : 0x70); teilt = !w && ziel2 != n && ziel2 < 4000; } else n = tab(c, 0x5C);
        if (n > 4000) goto ende; o.c = n; if (n != c + 1 || (w > 1 && !k->zahl)) { o.f = n; o.ab = cd_a + r32(D(0x65323C) + (n << 6) + 0x10); if (w > 1 && k->zahl) goto ende;
            if (!w) { int zk = ziel_kette(n);
                if (zk && K[zk].zahl && k->zahl < Z_AB) {      /* der Vorrat ist knapp und das Ziel schon entpackt */
                    if (teilt && n_wl < N_WEICHEN) { wl[n_wl].o = vor; wl[n_wl].ziel = ziel2; wl[n_wl++].serie = serie + (u32)k->zahl; }
                    struct eintrag *x = an(&K[zk], 0); x->quelle = vor.puffer; x->sq = probe(vor.puffer); for (int j = 0; j < K[zk].zahl; j++) k->i[(k->kopf + k->zahl + j) % VOR_N] = K[zk].i[(K[zk].kopf + j) % VOR_N];
                    k->zahl += K[zk].zahl; k->o = K[zk].o; K[zk].zahl = K[zk].kopf = 0; K[zk].gut = 1; vorab_z.ziele++; return beginnen(0); } } } }
    if (o.ab < cd_a || o.ab + 12 > cd_e) goto ende; const u8 *hier = alt_block(o.ab); if (hier) memcpy(kpf, hier, 12); else { if (!roh_bereit(o.ab, 12)) return 0; if (!roh_lesen(ABBILD, o.ab, kpf, 12)) goto ende; } l = kpf[0] & 0xFFFFFF; if (l < 16 || l > VOR_BL || o.ab + l > cd_e || (kpf[2] & 0xFFFF) != 0x5649) goto ende; if (!hier && !roh_bereit(o.ab, l)) return 0;
    if (w > 1 && !k->zahl && !(kpf[0] >> 31)) goto ende;      /* haengt vom vorigen Bild ab: nicht im Voraus moeglich */
    int ns = (int)((l + SEITE - 1) / SEITE), s = platz_da(ns); if (s < 0) return 0; struct eintrag *x = &e[i]; x->a = VOR_BLOCK + (u32)s * SEITE; if (hier) memmove(gm + x->a, hier, l); else memcpy(gm + x->a, kpf, 12);
    if (!hier && !roh_lesen(ABBILD, o.ab + 12, gm + x->a + 12, l - 12)) { seiten_frei(s, ns); goto ende; }
    if (teilt && n_wl < N_WEICHEN) { wl[n_wl].o = vor; wl[n_wl].ziel = ziel2; wl[n_wl++].serie = serie + (u32)k->zahl; }
#ifdef RAND_PRUEF                           /* Pruefbau: Beschreibt jemand die Puffer ab diesem Byte (128000: hinter dem Bild)? */
    { static u8 da[P_N]; static u32 n, f; u32 m = 0, von = 0, bis = 0; if (p > 2) { for (u32 i = RAND_PRUEF; i < VOR_ABSTAND; i += 4) { if (da[p] && r32(z + i) != 0xA5C3965Au) { if (!m++) von = i; bis = i; } w32(z + i, 0xA5C3965Au); } da[p] = 1; if (m) f++, plat_log("RAND beschrieben: %u Worte, %u bis %u\n", (unsigned)m, (unsigned)von, (unsigned)bis); if (!(++n % 100)) plat_log("RAND %u geprueft, %u beschrieben\n", (unsigned)n, (unsigned)f); } }
#endif
    e_da[i] = 1; belegt[p] = 1; x->p = p; x->b = s; x->n = ns; x->ganz = (int)(kpf[0] >> 31); x->quelle = vor.puffer; x->ab = o.ab; x->ende = o.ab + l; x->sq = probe(vor.puffer); o.ab += l; o.puffer = z; k->o = x->o = o;
    memcpy(&vc, &cpu, offsetof(Cpu, rk)); vc.nach = 0; vc.df = 0; vc.r[SP] = VOR_STAPEL; w32(VOR_STAPEL, VOR_ENDE); vc.r[AX] = x->a + 12; vc.ip = ENTPACKER; laeuft = 1; l_i = i; l_k = w; weg = 0; return 1;
ende: k->gut = 0; return 0; }
/* Ruecksprung um hoechstens RUECK Bilder: Hauptkette, Nebenkette und Weichen beiseite legen. Hinten faellt weg, was die Bruecke an Platz braucht */
#define RUECK 24
#define NAH 64
/* Steht das Spiel kurz vor dieser Kette? Entweder liegt sie auf der CD dicht dahinter, oder die Streckentabelle fuehrt in hoechstens NAH Bildern hin (Ruecksprung ueber den Rundenanfang) */
static int vor_ihr(struct kette *k){
    struct eintrag *x = an(k, 0); if (x->ende - cd_stelle - 1 < RUECK * VOR_BL) return 1;
    u32 c = r32(D(0x4781BD)); for (int j = 0; j <= NAH && c <= 4000; j++) { if (c == x->o.c) return 1; c = tab(c, 0x5C); } return 0; }
static int beiseite(void){
    struct kette *k = &K[0]; if (rest.k.zahl) { if (vor_ihr(&rest.k)) return 1; rest_weg(); }      /* noch einmal zurueck: Die alte Kette liegt schon bereit */
    if (k->zahl < 2 || !vor_ihr(k)) return 0; int m = VOR_N - 2 - RUECK - K[1].zahl - ziele_platz();
    while (k->zahl > m) { loeschen(k->i[(k->kopf + k->zahl - 1) % VOR_N]); k->zahl--; k->o = an(k, k->zahl - 1)->o; k->gut = 1; } while (n_wl && (int)(wl[n_wl - 1].serie - serie) >= k->zahl) if (!--n_wl) kette_weg(&K[1]);
    rest.k = K[0]; rest.neben = K[1]; memcpy(rest.wl, wl, sizeof wl); rest.n_wl = n_wl; rest.serie = serie; K[0].zahl = K[0].kopf = K[0].gut = K[1].zahl = K[1].kopf = K[1].gut = 0; n_wl = 0; vorab_z.rueck++; RLOG("beiseite"); return 1; }
/* Die Hauptkette endet dort, wo die beiseite gelegte beginnt, mit demselben Bild, nur in einem anderen Puffer */
static void anhaengen(void){
    RLOG("angehaengt"); struct kette *k = &K[0], *a = &rest.k; int z = k->zahl; u32 q = k->o.puffer; an(a, 0)->quelle = q; for (int j = 0; j < a->zahl; j++) k->i[(k->kopf + z + j) % VOR_N] = a->i[(a->kopf + j) % VOR_N];
    k->zahl += a->zahl; k->o = a->o; k->gut = a->gut; a->zahl = a->kopf = a->gut = 0;
    if (n_wl) kette_weg(&rest.neben); else { K[1] = rest.neben; rest.neben.zahl = rest.neben.kopf = rest.neben.gut = 0; if (rest.n_wl && rest.wl[0].serie == rest.serie) { if (K[1].zahl) an(&K[1], 0)->quelle = q; else K[1].gut = 0; } }
    for (int j = 0; j < rest.n_wl && n_wl < N_WEICHEN; j++) { wl[n_wl] = rest.wl[j]; if (wl[n_wl].serie == rest.serie) wl[n_wl].o.puffer = q; wl[n_wl++].serie += serie + (u32)z - rest.serie; }
    rest.n_wl = 0; }
#ifndef VOR_ERST
#define VOR_ERST 24
#endif
#ifndef VOR_SOCKEL
#define VOR_SOCKEL 8
#endif
/* Welche Kette ist dran? Welchen Weg der Wagen an der naechsten Weiche nimmt, steht erst kurz vorher fest: Reicht die Hauptkette um VOR_ERST Bilder weiter
 * dahinter als die Nebenkette, ist diese an der Reihe, aber nur bis VOR_SOCKEL Bilder: Meist werden sie weggeworfen. Mehr bekommt sie erst, wenn die Hauptkette voll ist */
static int anfangen(void){
    if (rest.k.zahl && K[0].gut && K[0].o.ab == an(&rest.k, 0)->ab && K[0].zahl + rest.k.zahl < VOR_N) { if (probe(K[0].o.puffer) == an(&rest.k, 0)->sq) anhaengen(); else rest_weg(); }
    if (n_wl && !K[1].gut && !K[1].zahl) { int j = (int)(wl[0].serie - serie); if (j > 0 || wl[0].o.puffer == r32(D(0x494FF8))) K[1].o = wl[0].o, K[1].gut = 1; }
    int neben = n_wl && K[1].gut && K[1].zahl < VOR_NEBEN; if (neben && K[1].zahl < VOR_SOCKEL && K[1].zahl < K[0].zahl - (int)(wl[0].serie - serie) - VOR_ERST && beginnen(1)) return 1;
    int steht = !r32(D(0x4A37BC)); if (steht) { wende(); for (int w = 2 + n_fest; w < 2 + n_ziel; w++) if (!voll(w) && beginnen(w)) return 1; }      /* langsame Fahrt: Standbilder zuerst */
    if (K[0].gut && K[0].zahl < Z_AB && beginnen(0)) return 1; if (!n_ziel && K[0].zahl >= Z_AB) { ziele_suchen(K[0].o.c); n_fest = n_ziel; } if (K[0].zahl >= Z_WENDE_AB) wende(); if (K[0].zahl >= Z_AB) for (int w = 2; w < 2 + (K[0].zahl >= Z_WENDE_AB ? n_ziel : n_fest); w++) if (!voll(w) && beginnen(w)) return 1;
    if (K[0].gut && K[0].zahl < VOR_N - 1 - ziele_platz() - (n_wl ? VOR_NEBEN - K[1].zahl : 0) && beginnen(0)) return 1; return neben && beginnen(1); }
#ifndef VOR_STUECK
#define VOR_STUECK 1000
#endif
/* am angefangenen Bild weiterarbeiten, bis es fertig ist, eine Unterbrechung ansteht oder 4 ms vorbei sind (Eingabe); 0 = nichts zu tun. Zugestellt wird die
 * Unterbrechung erst im Hauptlauf, also nie im Zustand des Entpackers. Nur der Zeitgeber beendet die Wartezeit des Spiels. eilig: das Spiel braucht das Bild jetzt */
int vorab_schritt(int eilig){
    if (!laeuft && !anfangen()) return 0; static Cpu haupt; struct eintrag *x = &e[l_i]; u32 q = r32(D(0x494FF4)), z = r32(D(0x494FF8)), d = r32(D(0x493DCC));
    memcpy(&haupt, &cpu, offsetof(Cpu, rk)); memcpy(&cpu, &vc, offsetof(Cpu, rk)); w32(D(0x494FF4), x->quelle); w32(D(0x494FF8), puffer(x->p)); w32(D(0x493DCC), 0);
    u32 t0 = plat_us(); do jit_lauf(VOR_STUECK); while (cpu.ip != VOR_ENDE && (eilig || (!hw_faellig() && plat_us() - t0 < 4000))); memcpy(&vc, &cpu, offsetof(Cpu, rk)); memcpy(&cpu, &haupt, offsetof(Cpu, rk)); w32(D(0x494FF4), q); w32(D(0x494FF8), z); w32(D(0x493DCC), d);
    if (vc.ip == VOR_ENDE) { laeuft = 0; if (weg) { weg = 0; loeschen(l_i); } else { struct kette *k = &K[l_k]; x->sz = probe(puffer(x->p)); k->i[(k->kopf + k->zahl++) % VOR_N] = (u8)l_i; vorab_z.bilder++; } }
    return 1; }
void vorab_fertig(void){ while (laeuft) vorab_schritt(1); vorab_eilig = 0; }
/* der Karte voraus sein: hinter der Kette, sonst hinter der letzten Stelle, an der das Spiel gelesen hat (nur in grossen Dateien, also Filmen) */
void vorab_pumpen(void){ if (K[0].gut) roh_voraus(K[0].o.ab, cd_e); else if (cd_ende - cd_anfang > 2000000) roh_voraus(cd_stelle, cd_ende); }
/* Neuer Bildmodus, also Ende des Rennens oder des Programms: Ein angefangenes Bild wird aufgegeben. Bis zum naechsten Rennen kann das Spiel neu geladen sein und mit ihm der Code des
 * Entpackers, der sich selbst aendert; fortgesetzt liefe er womoeglich nie zu Ende. Von vorn begonnen richtet er sich selbst neu ein */
void vorab_vergessen(void){
#ifdef PROTOKOLL
    if (laeuft) plat_log("Angefangenes Bild aufgegeben\n");
#endif
    leeren(); rest_weg(); ziele_weg(); alt_leeren(); 
#ifndef ALT_PROBE
    if (laeuft) { loeschen(l_i); laeuft = weg = 0; } vorab_eilig = 0;
#endif
    }
static int passt(const struct eintrag *x){ return x->ende == cd_stelle && x->quelle == r32(D(0x494FF4)) && probe(x->quelle) == x->sq && probe(puffer(x->p)) == x->sz; }
/* Etwa jedes 16. Bild des Films steht fuer sich, haengt also nicht vom vorigen ab. Dorthin springt das Spiel, wenn der Wagen haengenbleibt oder versetzt wird.
 * Liegt es weiter hinten in der Kette, geht es dort weiter */
static int einstieg(struct kette *k){ for (int j = 0; j < k->zahl; j++) { struct eintrag *x = an(k, j); if (x->ende == cd_stelle) return x->ganz && probe(puffer(x->p)) == x->sz ? j : -1; } return -1; }
static void vorderstes_weg(struct kette *k){ aufheben(k->i[k->kopf]); k->kopf = (k->kopf + 1) % VOR_N; k->zahl--; }
/* Das Spiel will das naechste Bild: 1 = liegt bereit, 0 = selbst entpacken, -1 = erst das angefangene fertigstellen */
int vorab_holen(u32 *z){
    struct kette *k = &K[0]; int da = K[0].zahl || K[1].zahl, j = 0; if (rest.k.zahl && !(k->zahl && passt(an(k, 0)))) { int e = einstieg(&rest.k); if (e >= 0) {      /* nach dem Ruecksprung geht es mitten in der beiseite gelegten Kette weiter */
        if (laeuft) { vorab_eilig = 1; return -1; }
        RLOG("Einstieg"); leeren(); K[0] = rest.k; K[1] = rest.neben; memcpy(wl, rest.wl, sizeof wl); n_wl = rest.n_wl; serie = rest.serie; rest.k.zahl = rest.k.kopf = rest.k.gut = rest.neben.zahl = rest.neben.kopf = rest.neben.gut = rest.n_wl = 0; da = 1; } }
    if (rest.k.zahl && !vor_ihr(&rest.k) && an(&rest.k, 0)->ende != cd_stelle) rest_weg();      /* daran vorbei */
    if (rest.k.zahl) RLOG("Bild");
    if (!da && !laeuft && rest.k.zahl && an(&rest.k, 0)->ende == cd_stelle && probe(r32(D(0x494FF4))) == an(&rest.k, 0)->sq) { leeren(); k->o.puffer = r32(D(0x494FF4)); anhaengen(); da = 1; }      /* das Spiel hat die Luecke selbst geschlossen */
    int zk = 0; if (!(k->zahl && passt(an(k, 0))) && !(K[1].zahl && passt(an(&K[1], 0)))) for (int w = 2; w < 2 + n_ziel; w++) if (K[w].zahl && !einstieg(&K[w])) { zk = w; da = 1; }      /* ein Sprung, dessen Ziel bereitliegt */
    if (!da && !laeuft) { leeren(); return 0; }      /* Vorrat aufgebraucht, das Spiel entpackt selbst: Dahinter wird neu angesetzt */
    int gut = k->zahl && passt(an(k, 0)); if (!gut && laeuft) { vorab_eilig = 1; return -1; }
    if (!gut) { int neben = K[1].zahl && passt(an(&K[1], 0)); if (!neben) { j = einstieg(k); if (j < 0) j = einstieg(&K[1]), neben = j >= 0; if (j < 0 && zk) { beiseite(); leeren(); K[0] = K[zk]; K[0].gut = 1; K[zk].zahl = K[zk].kopf = 0; K[zk].gut = 1; vorab_z.ziele++; j = 0; neben = 0; } else if (j >= 0) vorab_z.einstiege++; }
        if (neben) { kette_weg(k); K[0] = K[1]; K[1].zahl = K[1].kopf = K[1].gut = 0; n_wl = 0; vorab_z.weichen++; } gut = j >= 0; }
#ifdef FALSCH_LOG
    if (!gut && da) { struct eintrag *x = k->zahl ? an(k, 0) : 0; int t = -1, g = 0; for (int i = 0; i < k->zahl; i++) if (an(k, i)->ende == cd_stelle) { t = i; g = an(k, i)->ganz; break; }
        u32 kf[3] = { 0 }; for (int i = 0; i < 1; i++) roh_lesen(ABBILD, cd_stelle, kf, 12); int nach = t; for (int i = t < 0 ? 0 : t; i < k->zahl; i++) if (an(k, i)->ganz) { nach = i; break; }
        plat_log("FALSCH %u ms: Zahl %d/%d, f %u c %u, Stelle passt %d, Quelle %d, sq %d, sz %d, in Kette bei %d ganz %d, naechstes ganzes %d, Art %x nach %u/%u, Abstand %d\n", (unsigned)(plat_us() / 1000), k->zahl, K[1].zahl, (unsigned)r32(D(0x47804E)), (unsigned)r32(D(0x4781BD)), x && x->ende == cd_stelle, x && x->quelle == r32(D(0x494FF4)), x && probe(x->quelle) == x->sq, x && probe(puffer(x->p)) == x->sz, t, g, nach, (unsigned)tab(r32(D(0x4781BD)), 0), (unsigned)tab(r32(D(0x4781BD)), 0x5C), (unsigned)tab(r32(D(0x4781BD)), 0x70), x ? (int)(cd_stelle - x->ende) : 0); }
#endif
    if (!gut) { if (da) vorab_z.falsch++; beiseite(); leeren(); return 0; }
    for (int i = 0; i < j; i++) vorderstes_weg(k); *z = puffer(an(k, 0)->p); vorab_z.treffer++; vorderstes_weg(k); serie += (u32)j + 1;
    while (n_wl && (s32)(wl[0].serie - serie) < 0) { kette_weg(&K[1]); memmove(wl, wl + 1, sizeof *wl * (size_t)--n_wl); }      /* Weiche vorbei: Die Hauptkette lag richtig */
    return 1; }
void vorab_ab(void){ vorab_ab_bei(r32(D(0x494FF8))); }           /* ab dem Bild, das gleich dort entsteht */
void vorab_ab_bei(u32 a){ if (K[0].zahl || laeuft || K[0].gut) return; leeren(); if (cd_a != cd_anfang) rest_weg(), ziele_weg(), alt_leeren(); K[0].o = (struct ort){ a, cd_stelle, r32(D(0x47804E)), r32(D(0x4781BD)) }; cd_a = cd_anfang; cd_e = cd_ende; K[0].gut = vorab_puffer_da(a); }
int vorab_stand(void){ return K[0].zahl * 1000 + K[1].zahl; }
int vorab_laeuft(void){ return laeuft; }
