/* SPDX-License-Identifier: GPL-3.0-or-later */
/* spiel.c - Stellen im Programm, an denen eigener Code uebernimmt. Nur Adressen (M.EXE der GOG-Fassung 1.01), kein Code des Spiels.
 * Deutsch, Englisch und Franzoesisch haben denselben Code; ihre Daten liegen um einen festen Betrag (dv) verschoben. D() rechnet eine Adresse der deutschen
 * Fassung um. Nur im Bereich der Texte (unter 0x4800B0) gibt es keinen festen Abstand */
#include "dos.h"
#include "platte.h"
static const struct { u32 a; u8 nr; } hk[] = { { 0x422774, 1 }, { 0x422076, 2 }, { 0x4223F0, 3 }, { 0x422403, 3 }, { 0x422416, 4 }, { 0x40F95B, 10 }, { 0x40F967, 7 }, { 0x412E60, 8 }, { 0x412151, 9 }, { 0x422932, 11 }, { 0x400435, 15 } };
#ifndef KONTO
#define KONTO 0x3000u                               /* so viel Rueckstand holt das Rennen auf, 0x100 = 5 ms */
#endif
u32 dv; static u32 auto_an, ja; static u32 cheats; static void cheats_rennen(void);
/* Im Rennen bleibt das fertige Bild im Puffer des Spiels liegen, und die Grafikeinheit liest es dort selbst (bild.offen). Erst bevor das Spiel den
 * Puffer wieder beschreibt, wird gewartet, bis sie fertig ist (Haken 8), oder das Spiel bekommt einen freien dritten Puffer (Haken 7). War das Bild
 * noch nicht an der Reihe, wird es doch noch kopiert */
struct bild_direkt bild; void (*bild_warten)(int vorletztes); static u8 veraltet[2];
#ifdef BILD_PRUEF                          /* Pruefbau: Hat jemand den Puffer beschrieben, ohne dass vorher ein Haken kam? */
static u32 summe, summen; static int nach; static u32 summe_von(void){ u32 h = 1; for (u32 i = 0; i < bild.n; i += 4) h = h * 31 + r32(bild.s + i); for (u32 i = 0; i < bild.n2; i += 4) h = h * 31 + r32(bild.s2 + i); return h; }
static void pruef(void){ if (summe_von() != summe) plat_log("PUFFER vorzeitig beschrieben %x, ip %x\n", (unsigned)bild.s, (unsigned)cpu.ip); if (!(++summen % 100)) plat_log("PUFFER %u geprueft\n", (unsigned)summen); }
#endif
void bild_fest(void){ if (!bild.offen) return;
#ifdef BILD_PRUEF
    pruef();
#endif
    if (bild.gezeigt) { bild_warten(0); veraltet[bild.z >> 17] = 1; } else { memcpy(vram + bild.z, gm + bild.s, bild.n); memcpy(vram + bild.z + bild.n, gm + bild.s2, bild.n2); veraltet[bild.z >> 17] = 0; } bild.offen = 0; }
/* Der Entpacker schreibt jedes Bild vollstaendig nach (D(0x494FF8)) und liest dabei nur aus (D(0x494FF4)). Ist das Ziel der Puffer, den die Grafikeinheit gerade
 * liest, bekommt er einen anderen */
static int bild_lassen(u32 z){
    if (!bild.offen || !bild.gezeigt || bild.s != z || !vorab_puffer_da(z)) { bild_fest(); return 0; }
    veraltet[bild.z >> 17] = 1; bild.offen = 0; vorab_frei(z);
#ifdef BILD_PRUEF
    static u32 z_; if (!(++z_ % 100)) plat_log("TAUSCH %u\n", (unsigned)z_); pruef(); nach = 1;
#endif
    return 1; }
static void bild_tauschen(void){ u32 z = r32(D(0x494FF8)), n; if (bild_lassen(z) && vorab_puffer(1, &n) >= 0) w32(D(0x494FF8), n); }
void bild_vergessen(void){ vorab_vergessen(); if (bild.offen && bild.gezeigt) bild_warten(0); bild.offen = 0; veraltet[0] = veraltet[1] = 0; }      /* neuer Bildmodus */
int bild_veraltet(void){ return veraltet[bild_start >> 17 & 1] && !(bild.offen && bild.z >> 17 == bild_start >> 17); }
/* Erkannt wird das Programm an Laenge und Pruefsumme der Datei (FNV-1a ueber 32-Bit-Worte, der Rest mit Nullen aufgefuellt) */
int spiel_vorbereiten(const u8 *datei, u32 dateilaenge){
    static const struct { u32 gross, summe, dv, auto_an, ja; } F[] = { { 1112031, 0x826BE8CA, 0, 0x4781A9, 0x474E77 }, { 1110335, 0xFDFFD5FA, 0u - 0x6A0, 0x477B05, 0x4747D7 }, { 1112015, 0xF06B7661, 0u - 0x10, 0x478191, 0x474E73 } };      /* deutsch, englisch, franzoesisch */
    unsigned f = 0; while (f < 3 && F[f].gross != dateilaenge) f++; if (f == 3) return 1; dv = F[f].dv; auto_an = F[f].auto_an; ja = F[f].ja;
    u32 h = 2166136261u, w; for (u32 i = 0; i < dateilaenge; i += 4) { w = 0; memcpy(&w, datei + i, dateilaenge - i < 4 ? dateilaenge - i : 4); h = (h ^ w) * 16777619u; } if (h != F[f].summe) return 1;
    for (unsigned i = 0; i < sizeof hk / sizeof *hk; i++) { gm[hk[i].a] = 0x0F; gm[hk[i].a + 1] = 0x0B; gm[hk[i].a + 2] = hk[i].nr; gm[hk[i].a + 3] = 0xC3; if (hk[i].nr > 6 && hk[i].nr < 11) memset(gm + hk[i].a + 3, 0x90, hk[i].nr == 8 ? 3 : 2); }
    static const u32 schub[] = { 0x427F76, 0x428682, 0x428ABE, 0x429667, 0x429992, 0x42A2B0 };      /* hier legt das Spiel den Schritt ab, um den es zwei zusammengestossene Wagen auseinanderschiebt */
    for (unsigned i = 0; i < sizeof schub / sizeof *schub; i++) memcpy(gm + schub[i], "\x0F\x0B\x0E\x90\x90\x90", 6);
#ifdef DEMO                                 /* Pruefbau: Jedes Rennen laeuft im Demo-Modus des Spiels, der Rechner faehrt auch den eigenen Wagen */
#ifdef DEMO_ECHT                            /* ... aber ohne Demo-Modus: ein gewoehnliches Rennen, in dem nur das Lenken vom Rechner kommt */
    gm[0x42C2BD] = 0xEB; gm[0x42D6FA] = gm[0x42D6FB] = 0x90;
#else
    w32(0x40049D, 0x90FFCB83u);
#endif
#endif
#ifdef VORAB_PRUEF
    memcpy(gm + 0x40F971, "\x0F\x0B\x0D\x90\x90\x90\x90", 7);
#endif
#ifdef KURZRENNEN                           /* Pruefbau: Der eigene Wagen gewinnt jeden Lauf (Haken 12 vor der Auswertung), sonst schiede er beim Probefahren aus */
    gm[0x405F7D] = 0x0F; gm[0x405F7E] = 0x0B; gm[0x405F7F] = 12; gm[0x405F80] = gm[0x405F81] = 0x90;
    memcpy(gm + 0x400513, "\x0F\x0B\x0C\xEB\x1E", 5);
#endif
    /* Vor dem Vorspann misst das Spiel fuenf Sekunden lang mit TEST25.UBB, ob es 25 Bilder je Sekunde schafft, sonst nimmt es die Fassung mit 12. Es schafft sie; laenger als
     * 9 Schritte (45 ms) braucht ein Bild nur, solange der Code noch uebersetzt wird. Darum mehr Zeit lassen und nach dem ersten Bild aufhoeren */
    gm[0x40F226] = 0x7F; w32(0x40F248, 0);
    bild_vergessen();
    /* Der zweite Bildpuffer liegt sonst fast genau zwei Durchgaenge des Datencaches (je 64 KB) hinter dem ersten: Altes und neues Bild verdraengen sich gegenseitig */
    w32(0x410A22, PUFFER); w32(0x410F99, PUFFER);
    w32(0x4429CF, D(0x4CEAE0));      /* eigener Stapel des Zeitgebers: 3 Byte tiefer, denn unausgerichtet kostet auf dem Pocket jeder Zugriff eine Ausnahme */
    return 0; }
u32 beginn_us, beginn_d;     /* fuer -DBILDLOG */
void haken(int nr){
    u32 *r = cpu.r;
    switch (nr) {
    case 1: { u32 z = (r[DI] - 0xA0000) * 4, n = r[CX] * 320, von = r32(r[SP] + 4);
        if (z + n <= VRAM_GROSS && r[SI] + n < GAST_ALLES) {
            if (bild.offen && !bild.gezeigt && !bild.n2 && (von == 0x4226FB || von == 0x42275B) && z == bild.z + bild.n && (z & 0x1FFFF) + n <= 128000) {      /* der Streifen darunter schliesst an; ihn beschreibt das Spiel im Rennen nie */
                bild.s2 = r[SI]; bild.n2 = n;
#ifdef RAND_PRUEF
                { static u32 v; if ((bild.s2 - bild.s) != v) v = bild.s2 - bild.s, plat_log("STREIFEN bei %x, Bild %x + %u, dann %u\n", (unsigned)bild.s2, (unsigned)bild.s, (unsigned)bild.n, (unsigned)n); }
#endif
#ifdef BILD_PRUEF
                summe = summe_von();
#endif
                r[SI] += 4; r[CX] = 0; bild_neu = 1; return; }
            if (bild.offen && (n > 9000 || (z < bild.z + bild.n + bild.n2 && bild.z < z + n))) bild_fest();
            if (bild_warten && (von == 0x4226E0 || von == 0x42273E) && n > 9000 && z < 0x40000 && (z & 0x1FFFF) + n <= 128000) {
#ifdef BILD_PRUEF
                if (nach) { nach = 0; pruef(); }      /* getauschter Puffer: bis hierher unberuehrt? */
#endif
                bild.z = z; bild.s = r[SI]; bild.n = n; bild.n2 = 0; bild.gezeigt = 0; bild.offen = 1;
#ifdef BILD_PRUEF
                summe = summe_von();
#endif
            }
            else { memcpy(vram + z, gm + r[SI], n); if (n > 9000) veraltet[z >> 17 & 1] = 0; } }
        r[SI] += 4; r[CX] = 0; bild_neu = 1; return; }   /* ECX Zeilen zu 320 Punkten von ESI in den planaren Bildspeicher */
    case 2: { u32 z = (r32(D(0x494FF0)) - 0xA0000) * 4; bild_fest(); if (z < VRAM_GROSS / 2) { memset(vram + z, 0, 128000); veraltet[z >> 17 & 1] = 0; } r[CX] = 0; bild_neu = 1; return; }      /* unsichtbare Seite loeschen */
    case 3: plat_pause(1000); return;         /* Pause zwischen zwei Stufen einer Blende */
    case 4: { u32 z = (r[AX] & 255) * 3, n = r[CX] * 3; if (z + n <= 768) memcpy(dac + z, gm + D(0x4940D8), n); r[SI] = D(0x4940D8) + n; r[DX] = (r[DX] & 0xFFFF0000u) | 0x3C9; r[CX] = 0; cpu.iff = 1; dac_neu = 1; pal_nr++;
#ifndef BILD_ALT
        if (bild_seite && pal_folgt) hw_warten();      /* auf diese Farben wartet das Bild: gleich zeigen, statt das Spiel erst noch mehrere Millisekunden weiterrechnen zu lassen */
#endif
        pal_folgt = 0; return; }      /* Palette setzen */
    case 11: vesa_ganz(r[SI]); cpu.iff = 1; bild_neu = bild_seite = 1; pal_folgt = 0; hw_warten(); return;      /* fertiges Menuebild (640 x 480) in den Bildspeicher: am Stueck statt durch das Fenster der Grafikkarte */
#ifdef KURZRENNEN
    case 12: { u32 b = D(0x4D1DC0), p = r32(b); plat_log("ZIEL Platz %u\n", (unsigned)p + 1); for (u32 i = 1; i < 8; i++) if (r32(b + 4 * i) < p) w32(b + 4 * i, r32(b + 4 * i) + 1); w32(b, r[AX] = 0); w32(D(0x4D2188), 0); w32(D(0x4D2140), 0); return; }
#endif
#ifdef VORAB_PRUEF                          /* Pruefbau: Das Spiel hat das Bild eben selbst entpackt; der Vorrat muss dasselbe enthalten */
    case 13: { cpu.ip = r32(D(0x52D668)) ? 0x40F97A : 0x40F984; if (!vorab_gehalten) return; static u32 n, f; u32 g = r32(D(0x494FF8)), gr = bild_h == 200 ? 172 * 320 : 350 * 320, m = 0;
        for (u32 i = 0; i < gr; i++) m += gm[g + i] != gm[vorab_gehalten + i]; if (m) f++, plat_log("VORAB anders: %u Byte, Film %u, Schatten %d\n", (unsigned)m, (unsigned)r32(D(0x4781BD)), vorab_stand());
        w32(D(0x494FF8), vorab_gehalten); vorab_gehalten = 0; if (!(++n % 100)) plat_log("VORAB %u Bilder verglichen, %u Abweichungen\n", (unsigned)n, (unsigned)f); return; }
#endif
    case 14: w32(D(0x4A38C0), r[BX]); if (!r[BX] && !r32(D(0x4A38BC))) w32(D(0x4A38BC), 8); return;      /* Zwei Wagen stehen genau ineinander: Mit dem Schritt 0 schoebe das Spiel sie ewig auseinander */
    case 15:       /* vor jedem Rennen. Mit "cheat" fragt das Spiel hier manchmal nach der Strecke; das Fenster braucht Pfeiltasten und wird deshalb uebergangen. Dafuer beginnt eine neue Meisterschaft auf der Strecke aus dem Core-Menue */
        if (cheats & CH_STRECKE && !r32(D(0x4D1BC8)) && !r32(D(0x4D1BC4))) { u32 s = (cheats & CH_STRECKE) >> 16; w32(D(0x4D1BC8), s < 6 ? s : 5); }
        cpu.ip = 0x400491; return;
    case 7: r[AX] = r32(D(0x52D644)); bild_tauschen(); return;
    case 10: { u32 z;
#ifdef VORAB_PRUEF                          /* Pruefbau: Das Spiel entpackt trotzdem selbst, beim naechsten Bild wird verglichen */
        if (vorab_laeuft()) { vorab_eilig = 1; cpu.ip = 0x40F95B; hw_warten(); return; }      /* der Entpacker aendert eigene Befehle: nie zwei Bilder zugleich */
#endif
#ifdef FILMLOG
        { static u32 vor; u32 b = r32(D(0x4781BD)); if (b != vor + 1) plat_log("FILM %u -> %u, frei %d, Vorrat %d, Stelle %x\n", (unsigned)vor, (unsigned)b, !r32(D(0x4A37BC)), vorab_stand(), (unsigned)cd_stelle); vor = b; }
#endif
        int k = vorab_holen(&z); if (k < 0) { cpu.ip = 0x40F95B; hw_warten(); return; }      /* der Hauptlauf stellt das angefangene Bild fertig, dann noch einmal */
        r[AX] = r32(D(0x52D644)); if (!k) { bild_tauschen(); vorab_ab(); return; }
#ifdef VORAB_PRUEF
        vorab_gehalten = z; bild_tauschen(); vorab_ab_bei(z); return;
#endif
        bild_lassen(r32(D(0x494FF8))); w32(D(0x494FF8), z); if (r32(D(0x493DCC)) == 1) w32(D(0x493DCC), 2); vorab_ab(); cpu.ip = 0x40F965; return; }      /* liegt bereit: Aufruf des Entpackers ueberspringen */
    case 8: {      /* Steht der Wagen, steht auch der Film: Das Spiel holt gleich den Hintergrund ohne Wagen in diesen Puffer zurueck. Liest die Grafikeinheit ihn noch, bekommt es einen anderen */
        u32 z = r32(D(0x494FF4)), n; if (bild_lassen(z) && vorab_puffer(1, &n) >= 0) w32(D(0x494FF4), z = n); r[DI] = z; return; }
    case 9: { cheats_rennen();      /* Beginn des naechsten Rennbilds. War das vorige zu spaet fertig, gilt als Beginn sein Termin (auf den Schritt der Spieluhr, 5 ms, gerundet), hoechstens aber 240 ms zurueck: So holen schnelle Bilder kleine Rueckstaende auf */
        u32 u = r32(D(0x485986)), t = (r32(D(0x4A3728)) + 255) & ~255u, d = 0; if (!r32(auto_an) && u - t < 0x80000000u) d = u - t > KONTO ? KONTO : u - t; r[AX] = u - d;
#ifdef BILDLOG
        beginn_us = plat_us(); beginn_d = d;
#endif
        return; } } }
int spiel_palette_folgt(void){ return r32(D(0x493DCC)) == 2; }

/* Rueckfragen (Speicherplatz ersetzen, laufendes Rennen verwerfen) wollen den Anfangsbuchstaben von "Ja" in der Sprache des Spiels */
int spiel_frage;
void spiel_wartet(void){ u32 z = r32(cpu.r[SP] + 4); spiel_frage = cpu.ip == 0x437BD5 && (z == 0x431059 || z == 0x40AF37); }      /* Ruecksprungziel des Tastenlesens: die beiden Rueckfragefenster */
/* Namensfeld ohne Tastatur: Die Menues fuer Spielstaende und Wiedergaben fragen je Bild ueber dieselbe Stelle nach Zeichen fuer das Namensfeld. Der letzte
 * Buchstabe wird im Feld selbst gewechselt; ein neuer kommt als Taste, damit das Spiel Laenge und Breite prueft. Steht noch der Vorgabename leerer Plaetze da
 * (Zeiger 4 Byte vor dem Buchstaben fuer „Ja“, bei Wiedergaben 190 Byte davor), beginnt der erste Druck einen neuen Namen */
static u32 name_us; static int name_an;
static u32 name_zeile = ~0u;      /* gewaehlter Platz: steht im Rahmen des aufrufenden Menues (Spielstaende 0x432622, Wiedergaben 0x433249) */
static void umbenennen(void);
void spiel_fragt(void){
    u32 sp = cpu.r[SP]; if (cpu.ip != 0x437BBD || r32(sp) != 0x4311AD) return; name_us = plat_us(); name_an = 1;
    u32 z = r32(sp + 0x2C), bp = r32(sp + 0x14); name_zeile = bp >= GAST - 4 ? ~0u : z == 0x432622 ? r32(bp - 8) : z == 0x433249 ? r32(bp - 12) : ~0u;
    int t = bios_taste(0); if (z == 0x432622 && name_zeile < 20 && t >= 0 && (t & 255) == 13) umbenennen(); }
/* Eingabetaste bei den Spielstaenden (das Spiel beachtet sie nur bei Wiedergaben): Name aus dem Feld in die Liste und in die Datei uebernehmen, 20 Plaetze zu
 * 256 Byte, vorn der Name. Der Spielstand selbst bleibt, leere Plaetze (-1 bei 0x34) auch */
static void umbenennen(void){
    char *p = (char *)gm + D(0x8EE018), n[24] = { 0 }; u32 a = D(0x8EE030) + 256 * name_zeile; if (!p[0] || r32(a + 0x34) == ~0u) return;
    for (int i = 0; i < 23 && p[i]; i++) n[i] = p[i];
    if (strncmp(n, (char *)gm + a, 24) && platte_aendern("TEXTE\\GAME.SAV", 256 * name_zeile, gm + a, n, 24)) memcpy(gm + a, n, 24); }
/* Wo der Zeiger im Namensfeld steht: 2 = auf dem gewaehlten Namen, 1 = sonst in der Liste, 0 = woanders */
int spiel_name_zeiger(void){ int x = (int)r32(D(0x485AD8)), y = (int)r32(D(0x485ADC)); if (!spiel_name_offen() || x <= 0x94 || x >= 0x154 || y < 0x24 || y >= 0x24 + 400) return 0; return (u32)(y - 0x24) / 20 == name_zeile ? 2 : 1; }
int spiel_name_offen(void){ if (name_an && plat_us() - name_us > 300000) name_an = 0; return name_an && !spiel_frage; }
void spiel_name(int was){
    static const char abc[] = " abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-'!?"; const int na = sizeof abc - 1;
    char *p = (char *)gm + D(0x8EE018); int n = 0; while (n < 23 && p[n]) n++; u32 v = r32(ja - 4); int leer = !n || (v < GAST - 24 && !strncmp(p, (char *)gm + v, 24));
    if (!leer && (v = r32(ja - 190)) < GAST - 24) { int i = 0; while (i < n && p[i] == (char)gm[v + (u32)i]) i++; if (i && !gm[v + (u32)i]) { while (i < n && p[i] >= '0' && p[i] <= '9') i++; leer = i == n; } }      /* Wiedergaben heissen ab Werk "Wiedergabe Nr.: 1" */
    if (was == 3) { if (leer) p[0] = 0; return; }
    if (!was) { p[leer ? 0 : n - 1] = 0; return; }
    if (leer) { p[0] = 'A'; p[1] = 0; return; }
    char l = p[n - 1]; if (was == 2) { bios_ablegen((u32)(u8)(l == ' ' ? 'A' : l >= '0' && l <= '9' ? '0' : 'a')); return; }
    const char *q = strchr(abc, l); p[n - 1] = q ? abc[(q - abc + was + na) % na] : 'a'; }
int spiel_sprache(void){ int z = gm[ja] | 32; return z == 'j' ? 'd' : z == 'o' ? 'f' : 'e'; }
int spiel_ja(void){ return taste_zu(gm[ja]); }
/* Cheats. Das Spiel kennt Startparameter (speed, map, cheat, money); jeder setzt nur einen Merker, der erst bei Gebrauch gelesen wird. Hier
 * werden dieselben Merker gesetzt, darum wirkt ein Schalter ohne Neustart. Solange nie einer an war, wird nichts geschrieben.
 * NOLANCE und debug fehlen: Mit NOLANCE bleibt schon das Original am Rennbeginn stehen, debug braucht eine Tastatur */
void spiel_cheats(u32 e){
    e &= CH_ALLE; if (!e && !cheats) return; cheats = e;
    w32(D(0x4CFE30), e & CH_TEMPO ? ~0u : 0); w32(D(0x4CFE24), e & CH_KARTE ? ~0u : 0); w32(D(0x4CFE54), e & CH_ABBRUCH ? ~0u : 0);
    w32(D(0x4CFE4C), e & (CH_GELD | CH_GELD_IMMER) ? ~0u : 0); if (e & CH_GELD_IMMER && r32(D(0x4E05D0)) < 99999) w32(D(0x4E05D0), 99999); }
/* Je Rennbild (Haken 9): Rundenzahl (der Startparameter nblaps ist wirkungslos, der Rennbeginn ueberschreibt ihn), Energie voll, Schild und Munition fallen nicht unter den Stand des vorigen Bildes. Nach einer Pause von mehr als 0,5 s (neues Rennen,
 * Pausenleiste) gilt der neue Stand */
static void cheats_rennen(void){
    static u32 t0, m[6]; u32 t = plat_us(); int neu = t - t0 > 500000; t0 = t;
    for (u32 i = 0; i < 6; i++) { u32 a = D(0x49D068) + 4 * i, v = r32(a); if (!neu && (s32)v < (s32)m[i] && cheats & (i == 5 ? CH_HEIL : CH_MUNITION)) w32(a, m[i]); else m[i] = v; }      /* fuenf Waffen, dann der Schild */
    if (cheats & CH_HEIL) w32(D(0x49D080), 65536); if (cheats & CH_RUNDEN) w32(D(0x4A3914), (cheats & CH_RUNDEN) >> 8); }
int spiel_ruecklauf_egal(void){ return cpu.ip - 0x422210 < 6; }
