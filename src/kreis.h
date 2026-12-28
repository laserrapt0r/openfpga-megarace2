/* SPDX-License-Identifier: GPL-3.0-or-later */
/* --- Kurze Schleifen auf Bytes -----------------------------------------------------------------------------------------
 * Eine Schleife, die an ihren eigenen Anfang zurueckspringt und nur aus einfachen Befehlen besteht (Addieren mit Uebertrag, Zaehlen, Bytes laden,
 * ablegen, umkopieren, vergleichen), wird als Ganzes uebersetzt: Was sich in ihr nicht aendert (Konstanten, auch vom Spiel umgeschriebene, und
 * feste Teile der Adressen), kommt einmal davor; jedes beschriebene Byte lebt in einem eigenen Register und kommt erst am Ausgang zurueck.
 * Den Rest der Register, deren Bytes sich aendern, hebt kr_hoch[] auf, falls er fuer die Adressen ohnehin gebraucht wird.
 * Rueckgabe: Zahl der erledigten x86-Befehle, 0 = passt nicht. */
#define K_MAX 14
#ifndef K_FACH
#define K_FACH 3
#endif
enum { K_ADD, K_ADC, K_ZAEHL, K_LADE, K_ABLAGE, K_KOPIE, K_CMP, K_TEST };
typedef struct { u8 art, g, k, z, qg, qk, cf, fest; s32 im; u32 patch; s8 b, i; s32 disp; u8 kr, ar; } Kb;   /* g,k: Ziel (Byte k bei z = 1); qg,qk: Quelle; cf: Uebertrag wird gebraucht; patch: Adresse des umgeschriebenen Operanden */
static u8 kr_vb[8][2], kr_wb[8], kr_w32[8], kr_zeig[8], kr_hoch[8]; static u32 kr_frei;
static int kr_neu(void){ static const u8 F[] = { a2, a3, a4, a5, a6, a7, ra, s10, s11, t4, t5 }; for (unsigned i = 0; i < sizeof F; i++) if (kr_frei >> F[i] & 1) { kr_frei &= ~(1u << F[i]); return F[i]; } return 0; }
/* Byte k von g lesen; sauber: obere Bits null */
static int kr_byte(int g, int k, int t, int sauber){ if (kr_wb[g] >> k & 1) return kr_vb[g][k]; if (!k) { if (!sauber) return RX(g); andi(t, RX(g), 255); return t; } srli(t, RX(g), 8); if (sauber) andi(t, t, 255); return t; }
static void kr_zurueck(const u8 *l){                   /* Gastregister wiederherstellen; l: gelesene Teile wie in teile() */
    for (int g = 0; g < 8; g++) { int r = RX(g); if (kr_zeig[g] && l[g]) sub(r, r, s1); int b = kr_wb[g], v0 = kr_vb[g][0], v1 = kr_vb[g][1]; if (!b || !l[g]) continue;
        if (b == 2) { srli(t0, r, 8); xor(t0, t0, v1); andi(t0, t0, 255); slli(t0, t0, 8); xor(r, r, t0); continue; }
        if (b == 1) { if (l[g] & 6) { if (kr_hoch[g]) or(r, kr_hoch[g], v0); else { andi(r, r, -256); or(r, r, v0); } } else mv(r, v0); continue; }
        slli(t0, v1, 8); or(t0, t0, v0); if (l[g] & 4) { if (kr_hoch[g]) or(r, kr_hoch[g], t0); else { srli(r, r, 16); slli(r, r, 16); or(r, r, t0); } } else mv(r, t0); } }
static int kreis(const In *b, int n, int nr, u8 (*tl)[8]){
    static Kb q[K_MAX]; u32 ip = b[0].ip; int m = 0, cc = -1, fl = -1, fdef = 0; u32 nach = 0;
    for (;; m++) { if (m >= n || m >= K_MAX) return 0; const In *d = &b[m]; Kb *e = &q[m]; int op = d->op; memset(e, 0, sizeof *e); e->b = e->i = -1; if (d->rep || d->a16 || d->seg > 4) return 0;
        if (d->esc ? (op & 0xF0) == 0x80 : op >> 4 == 7) { if (d->imm != ip || m < 3) return 0; cc = op & 15; nach = d->ip + d->len; break; }
        if (d->esc || d->osz != 4) return 0; int st = BIT(b_stelle, d->ip), u, f; flg(d, &u, &f); fdef |= f; if (f) fl = m;
        if ((op & 0xF0) == 0x40) { e->art = K_ZAEHL; e->z = 4; e->g = op & 7; e->im = op & 8 ? -1 : 1; if (st) return 0; }
        else if ((op == 0x81 || op == 0x83 || op == 0x80) && !d->mem && (d->reg == 0 || d->reg == 2 || (d->reg == 7 && op == 0x80))) { e->z = op == 0x80 ? 1 : 4; e->art = d->reg == 7 ? K_CMP : d->reg ? K_ADC : K_ADD; e->g = d->rm; e->im = (s32)d->imm; if (st) { if (op == 0x83 || d->reg == 7) return 0; e->patch = d->ip + 2; } }
        else if (op == 0xF6 && !d->mem && d->reg == 0 && !st) { e->art = K_TEST; e->z = 1; e->g = d->rm; e->im = (s32)d->imm; }
        else if (op == 0x88 || op == 0x8A) { if (st) return 0; e->z = 1; if (!d->mem) { e->art = K_KOPIE; e->g = op == 0x8A ? d->reg : d->rm; e->qg = op == 0x8A ? d->rm : d->reg; } else { if (d->sc || d->base < 0 || d->base == d->idx) return 0; e->b = d->base; e->i = d->idx; e->disp = d->disp; if (op == 0x8A) { e->art = K_LADE; e->g = d->reg; } else { e->art = K_ABLAGE; e->qg = d->reg; } } }
        else return 0;
        if (e->z == 1) { e->k = e->g >> 2; e->g &= 3; e->qk = e->qg >> 2; e->qg &= 3; e->im &= 255; } }
    if (fl < 0 || (cc >> 1 != 1 && cc >> 1 != 2) || ((live_in | leben(nach, 0)) & fdef)) return 0;      /* nur B, AE, E, NE */
    { const Kb *e = &q[fl]; if (e->art != K_CMP && ((e->art != K_TEST && e->art != K_ZAEHL) || cc >> 1 != 2)) return 0; }
    /* Wer schreibt was, und was muss schon beim Eintritt stimmen? */
    static u8 roh[8]; int cf_da = 0; memset(kr_wb, 0, 8); memset(kr_w32, 0, 8); memset(kr_zeig, 0, 8); memset(kr_hoch, 0, 8); memset(roh, 0, 8);
    for (int j = 0; j < m; j++) { Kb *e = &q[j]; if (e->art <= K_ZAEHL) { if (e->z == 4) kr_w32[e->g]++; else kr_wb[e->g] |= (u8)(1 << e->k); } else if (e->art == K_LADE || e->art == K_KOPIE) kr_wb[e->g] |= (u8)(1 << e->k); }
    if (kr_w32[SP]) return 0; for (int g = 0; g < 8; g++) if (kr_w32[g] && kr_wb[g]) return 0;
    { u8 da[8] = { 0 };
#define LIEST(g_, k_) do { if (kr_wb[g_] >> (k_) & 1 && !(da[g_] >> (k_) & 1)) roh[g_] |= (u8)(1 << (k_)); } while (0)
    for (int j = 0; j < m; j++) { Kb *e = &q[j];
        for (int h = 0; h < 2; h++) { int g = h ? e->i : e->b; if (g < 0) continue; if (g == SP || kr_wb[g] == 2) return 0; LIEST(g, 0); LIEST(g, 1); }
        if (e->art == K_ABLAGE || e->art == K_KOPIE) LIEST(e->qg, e->qk);
        if ((e->art <= K_ADC && e->z == 1) || e->art >= K_CMP) LIEST(e->g, e->k);
        if (e->art == K_ADC && !cf_da) return 0;
        if (e->art <= K_ADC || e->art >= K_CMP) { cf_da = 1; for (int x = j + 1; x < m; x++) { if (q[x].art == K_ADC) { e->cf = 1; break; } if (q[x].art == K_ADD || q[x].art >= K_CMP) break; } if (e->cf && e->art >= K_CMP) return 0; }
        if ((e->art <= K_ADC && e->z == 1) || e->art == K_LADE || e->art == K_KOPIE) da[e->g] |= (u8)(1 << e->k); } }
    for (int g = BP; g < 8; g++) { int gut = kr_w32[g] > 0; for (int j = 0; j < m && gut; j++) { const Kb *e = &q[j]; if (e->z == 4 && e->g == g && e->art != K_ZAEHL) gut = 0; if ((e->b == g && (e->i >= 0 || e->disp < -2000 || e->disp > 2000)) || e->i == g) gut = 0; } kr_zeig[g] = (u8)gut; }
    /* Register verteilen */
    kr_frei = 1u << a2 | 1u << a3 | 1u << a4 | 1u << a5 | 1u << a6 | 1u << a7 | 1u << ra | 1u << s10 | 1u << s11 | 1u << t4 | 1u << t5;
    for (int g = 0; g < 4; g++) for (int k = 0; k < 2; k++) { kr_vb[g][k] = 0; if (kr_wb[g] >> k & 1 && !(kr_vb[g][k] = (u8)kr_neu())) return 0; }
    for (int j = 0; j < m; j++) { Kb *e = &q[j];
        if (e->art <= K_ADC && (e->patch || e->z == 4)) { if (!(e->kr = (u8)kr_neu())) return 0; } else if (e->art == K_CMP && !(e->im == 128 && cc >> 1 == 1)) { if (!(e->kr = (u8)kr_neu())) return 0; }
        if (e->b >= 0 && !kr_zeig[e->b]) if (!(e->ar = (u8)kr_neu())) return 0; }
    /* davor */
    alle_daheim(live_in); fpu_ordnen(); pool_leer();
    { u32 h0 = (u32)gm + ip, p = (h0 + 0x800) & 0xfffff000u; int da = 0;
    for (int j = 0; j < m; j++) { Kb *e = &q[j]; if (!e->kr) continue; if (!e->patch) { li(e->kr, (u32)e->im); continue; }
        u32 h = (u32)gm + e->patch; s32 o = (s32)(h - p); if (o < -2040 || o > 2030) { p = (h + 0x800) & 0xfffff000u; o = (s32)(h - p); da = 0; } if (!da) { li(t2, p); da = 1; }
        if (e->z == 1) I(4, e->kr, t2, o, 3); else if (!(h & 3)) lw(e->kr, t2, o); else { int s = (int)(h & 3); lw(e->kr, t2, o - s); lw(t1, t2, o - s + 4); srli(e->kr, e->kr, 8 * s); slli(t1, t1, 32 - 8 * s); or(e->kr, e->kr, t1); } } }
    u32 *eins[K_MAX]; int n_eins = 0;             /* umgeschriebener Summand -1: Der Interpreter macht einen Befehl, dann geht es mit dem naechsten weiter */
    for (int j = 0; j < m; j++) { const Kb *e = &q[j]; if (e->art == K_ADC && e->z == 4 && e->cf && e->patch) { addi(t0, e->kr, 1); eins[n_eins++] = bra(BEQ, t0, x0); } }
    for (int j = 0; j < m; j++) { Kb *e = &q[j]; if (!e->ar) continue; int z = s1;      /* fester Teil der Adresse */
        for (int h = 0; h < 2; h++) { int g = h ? e->i : e->b, r; if (g < 0 || kr_w32[g]) continue; r = RX(g); if (kr_hoch[g]) r = kr_hoch[g]; else if (kr_wb[g] & 1) { int h_ = kr_neu(); if (h_) kr_hoch[g] = (u8)h_; else h_ = t0; if (kr_wb[g] == 1) andi(h_, r, -256); else { srli(h_, r, 16); slli(h_, h_, 16); } r = h_; } else if (kr_wb[g]) { srli(t0, r, 16); slli(t0, t0, 16); r = t0; } add(e->ar, z, r); z = e->ar; }
        if (e->disp < -2048 || e->disp > 2047) { li(t0, (u32)e->disp); add(e->ar, z, t0); z = e->ar; e->disp = 0; } if (z == s1) mv(e->ar, s1); }
    for (int g = 0; g < 4; g++) for (int k = 0; k < 2; k++) if (roh[g] >> k & 1) { int v = kr_vb[g][k]; if (k) { srli(v, RX(g), 8); andi(v, v, 255); } else andi(v, RX(g), 255); }
    for (int g = 0; g < 8; g++) if (kr_zeig[g]) add(RX(g), RX(g), s1);
#ifdef JIT_PRUEF
    zaehl(nr); u32 *lang[K_FACH];
#endif
    fw_leer(); merke(); u32 *oben = cp, *zu[K_FACH];
    for (int x = 0; x < K_FACH; x++) {      /* mehrere Durchgaenge je Ruecksprung */
    for (int j = 0; j < m; j++) { const Kb *e = &q[j]; int r = e->z == 4 ? RX(e->g) : kr_vb[e->g][e->k], p = 0;
        if (e->b >= 0) { if (kr_zeig[e->b]) p = RX(e->b); else { p = e->ar; for (int h = 0; h < 2; h++) { int g = h ? e->i : e->b; if (g < 0) continue; if (kr_w32[g]) { add(t0, p, RX(g)); p = t0; } if (kr_wb[g] & 2) { slli(t1, kr_vb[g][1], 8); add(t0, p, t1); p = t0; } if (kr_wb[g] & 1) { add(t0, p, kr_vb[g][0]); p = t0; } } } }
        switch (e->art) {
        case K_ZAEHL: addi(r, r, e->im); break;
        case K_ADD: if (e->z == 4) { add(r, r, e->kr); if (e->cf) sltu(t3, r, e->kr); } else { if (e->kr) add(t0, r, e->kr); else addi(t0, r, e->im); if (e->cf) srli(t3, t0, 8); andi(r, t0, 255); } break;
        case K_ADC: if (e->z == 4 && e->cf && (e->patch || e->im != -1)) { add(t1, e->kr, t3); add(r, r, t1); sltu(t3, r, t1); }      /* stimmt, ausser kr = -1: siehe eins */
            else if (e->z == 4) { add(r, r, e->kr); if (e->cf) sltu(t1, r, e->kr); add(r, r, t3); if (e->cf) { sltu(t3, r, t3); or(t3, t3, t1); } } else { if (e->kr) add(t0, r, e->kr); else addi(t0, r, e->im); add(t0, t0, t3); if (e->cf) srli(t3, t0, 8); andi(r, t0, 255); } break;
        case K_LADE: I(4, r, p, e->disp, 3); break;
        case K_ABLAGE: S(0, kr_byte(e->qg, e->qk, t1, 0), p, e->disp, 0x23); break;
        case K_KOPIE: { int s = kr_byte(e->qg, e->qk, r, 1); if (s != r) mv(r, s); break; } } }
    /* Bedingung: raus, wenn sie nicht mehr gilt */
    { const Kb *e = &q[fl]; int gilt = !(cc & 1);      /* 1: springt bei B oder E */
    if (e->art == K_ZAEHL) zu[x] = bra(gilt ? BNE : BEQ, RX(e->g), x0);
    else { int hoch = e->im == 128; if (hoch && (e->art == K_TEST || cc >> 1 == 1)) { int r = kr_wb[e->g] >> e->k & 1 ? kr_vb[e->g][e->k] : RX(e->g); slli(t0, r, kr_wb[e->g] >> e->k & 1 ? 24 : 24 - 8 * e->k); zu[x] = bra(gilt ? BLT : BGE, t0, x0); }      /* oberstes Bit des Bytes */
        else { int r = kr_byte(e->g, e->k, t0, 1); if (e->art == K_TEST) { andi(t0, r, e->im); zu[x] = bra(gilt ? BNE : BEQ, t0, x0); } else zu[x] = bra(cc >> 1 == 1 ? (gilt ? BGEU : BLTU) : (gilt ? BNE : BEQ), r, e->kr); } }
#ifdef JIT_PRUEF                              /* gezaehlt wird je Durchgang; nach vielen ist Schluss, damit der Vergleich mitkommt */
    li(t0, (u32)&blk_zahl); lw(t1, t0, 0); addi(t1, t1, m + 1); sw(t1, t0, 0); li(t0, 600); lang[x] = bra(BGEU, t1, t0);
#endif
    } }
    static const u8 ALLES[8] = { 7, 7, 7, 7, 7, 7, 7, 7 }; addi(t6, t6, -K_FACH);
    s32 o = weg(cp, oben); if (o < -4000) return -1; w(benc(BGE, t6, x0, o));
#ifdef JIT_PRUEF
    for (int x = 0; x < K_FACH; x++) fix(lang[x]);
#endif
    fw_leer(); kr_zurueck(ALLES); raus(ip);
    if (n_eins) { for (int j = 0; j < n_eins; j++) fix(eins[j]); ruf_c(ip, (void *)c_schritt); zaehl(nr + 1); raus(ip + b[0].len); }
    for (int x = 0; x < K_FACH; x++) fix(zu[x]); fw_leer();
#ifdef JIT_PRUEF
    li(t0, (u32)&blk_zahl); lw(t1, t0, 0); addi(t1, t1, m + 1); sw(t1, t0, 0); kr_zurueck(ALLES); raus(nach); (void)tl;
#else
    kr_zurueck(tl[m + 1]); (void)nr;
#endif
    pool_leer(); memset(kz, 0, sizeof kz); cxk = -1; return m + 1; }
