/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Pruefbau (-DKURZ_PRUEF): jeden verkuerzten Block unabhaengig zuruecklesen und mit der langen Fassung vergleichen: Befehle, Sprungziele, Tabellen */
static u32 kp_alt[N_KURZ + 1]; static u32 kp_bl, kp_bef, kp_kurz, kp_feh, kp_ziel[4096]; static int kp_nz;
static void kp_fehler(const char *was, u32 wo, u32 a, u32 b){ if (kp_feh++ < 40) plat_log("KURZFEHLER %s bei %x: %x statt %x\n", was, (unsigned)wo, (unsigned)b, (unsigned)a); }
static u32 kp_lang(u32 c){                              /* 16 Bit -> gleichwertiger 32-Bit-Befehl nach dem RISC-V-Handbuch; 0 = unerwartet */
    u32 q = c & 3, f = c >> 13, d = c >> 7 & 31, b = c >> 2 & 31; s32 im = (s32)((c >> 12 & 1 ? 0xFFFFFFE0u : 0) | b);
    if (q == 1 && f == 0) return d || !(c & 0x107C) ? (u32)im << 20 | d << 15 | d << 7 | 0x13 : 0;
    if (q == 1 && f == 2) return d ? (u32)im << 20 | d << 7 | 0x13 : 0;
    if (q == 1 && f == 3) return d && d != 2 && im ? (u32)im << 12 | d << 7 | 0x37 : 0;
    if (q == 1 && f == 5) { u32 o = (c >> 12 & 1 ? 0xFFFFF800u : 0) | (c >> 11 & 1) << 4 | (c >> 9 & 3) << 8 | (c >> 8 & 1) << 10 | (c >> 7 & 1) << 6 | (c >> 6 & 1) << 7 | (c >> 3 & 7) << 1 | (c >> 2 & 1) << 5; return jenc(0, (s32)o); }
    if (q == 2 && f == 0) return d && b && !(c >> 12 & 1) ? b << 20 | d << 15 | 1u << 12 | d << 7 | 0x13 : 0;
    if (q == 2 && f == 4 && !(c >> 12 & 1)) return !d ? 0 : b ? b << 20 | d << 7 | 0x33 : d << 15 | 0x67;
    if (q == 2 && f == 4) return d && b ? b << 20 | d << 15 | d << 7 | 0x33 : 0;
    return 0; }
static u32 kp_form(u32 i){                              /* verschiedene Schreibweisen desselben Befehls angleichen */
    u32 op = i & 127, d = i >> 7 & 31, f = i >> 12 & 7, a = i >> 15 & 31, b = i >> 20 & 31;
    if (op == 0x33 && !f && !(i >> 25)) { if (a > b) { u32 h = a; a = b; b = h; } if (!a) return b << 15 | d << 7 | 0x13; return b << 20 | a << 15 | d << 7 | 0x33; } return i; }
static void kp_vorher(u32 *start, int n){ if (n <= N_KURZ) memcpy(kp_alt, start, (size_t)n * 4); kp_nz = 0; for (int k = 0; k < n_kette && kp_nz < 4096; k++) kp_ziel[kp_nz++] = tbl[kette[k] - LO]; }
static void kp_nachher(u32 *start, int n, int nk, const u32 *karte_alt){
    u16 *z = (u16 *)start; int i = 0; u32 pos = 0; kp_bl++;
    for (; i < n; i++) { u32 alt = kp_alt[i], hier = (u32)(z + pos), neu; if (pos != k_neu[i]) { kp_fehler("Lage", hier, k_neu[i], pos); return; } if (alt == LUECKE && k_neu[i + 1] == pos) continue;
        if ((z[pos] & 3) == 3) { neu = z[pos] | (u32)z[pos + 1] << 16; pos += 2; } else { neu = kp_lang(z[pos]); pos++; kp_kurz++; if (!neu) { kp_fehler("Form", hier, alt, z[pos - 1]); continue; } } kp_bef++;
        u32 op = alt & 127, von = (u32)(start + i);
        if (op == 0x63 || op == 0x6F) { u32 za = von + (u32)sprungweite(alt), zn = hier + (u32)sprungweite(neu), soll = za >= (u32)start && za <= (u32)(start + n) ? (u32)(z + k_neu[(za - (u32)start) / 4]) : za; u32 m = op == 0x63 ? 0x01FFF07Fu : 0xFFFu;
            if ((alt & m) != (neu & m)) kp_fehler("Sprung", hier, alt, neu); if (soll != zn) kp_fehler("Ziel", hier, soll, zn); if (soll & 3 && soll >= (u32)start && soll <= (u32)(start + n)) kp_fehler("krummes Ziel", hier, 0, soll); continue; }
        if (op == 0x17 && i + 1 < n && (kp_alt[i + 1] & 127) == 0x67) { u32 a2_ = kp_alt[i + 1], n2 = z[pos] | (u32)z[pos + 1] << 16, za = von + (alt & 0xfffff000u) + (u32)((s32)a2_ >> 20), zn = hier + (neu & 0xfffff000u) + (u32)((s32)n2 >> 20); if (za != zn || (alt ^ neu) & 0xfff || (a2_ ^ n2) & 0xfffff) kp_fehler("fern", hier, za, zn); i++; pos += 2; continue; }
        if (op == 0x17 && hier & 3) kp_fehler("auipc krumm", hier, 0, hier);
        if (kp_form(alt) != kp_form(neu)) kp_fehler("Befehl", hier, alt, neu); }
    for (int k = 0; k < n_neu; k++) { s32 j = neu_off[k]; u32 w_ = (u32)offen[j].w; if (w_ & 3 || w_ < (u32)start || w_ >= (u32)cp || (*offen[j].w & 127) != 0x6F) kp_fehler("offener Sprung", w_, 0x6F, w_ & 3 ? 0 : *offen[j].w); if (offen_b[j] && ((u32)offen_b[j] & 3 || (*offen_b[j] & 127) != 0x63)) kp_fehler("offener Zweig", (u32)offen_b[j], 0x63, 0); }
    for (int k = 0; k < kp_nz; k++) { u32 a = kp_ziel[k], b = tbl[kette[k] - LO], soll = a >= (u32)start && a < (u32)(start + n) ? (u32)(z + k_neu[(a - (u32)start) / 4]) : a; if (b != soll) kp_fehler("tbl", kette[k], soll, b); }
    for (int k = nk; k < n_karte; k++) if (karte[k].c != (u32)(z + k_neu[(karte_alt[k - nk] - (u32)start) / 4])) kp_fehler("karte", karte[k].ip, 0, karte[k].c);
    if (pos != k_neu[n] || (u32)cp & 3 || (u32)cp != (u32)(z + pos)) kp_fehler("Ende", (u32)cp, k_neu[n], pos);
    if (kp_bl % 1000 == 0) plat_log("KURZ %u Ketten, %u Befehle, %u kurz, %u Fehler, %u Leerungen\n", (unsigned)kp_bl, (unsigned)kp_bef, (unsigned)kp_kurz, (unsigned)kp_feh, (unsigned)kp_leer); }
