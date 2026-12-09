/* Fuzzing al decodoarelor cu AddressSanitizer + UBSan:
 *   cc -std=c99 -g -O1 -fsanitize=address,undefined native/fuzz_core.c -o /tmp/fz -lm && /tmp/fz 20000
 */
#include "bitshrink_core.c"
#include <stdio.h>

static u64 s = 88172645463325252ULL;
static u32 rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (u32)(s >> 16); }

static void gen(u8 *d, i64 n) {
    int mode = rnd() % 4;
    for (i64 i = 0; i < n; i++)
        d[i] = mode == 0 ? (u8)rnd() : mode == 1 ? (u8)(rnd() % 3) : mode == 2 ? (u8)((i / 7) % 5) : (i > 20 && rnd() % 8 ? d[i - 17] : (u8)rnd());
}
int main(int argc, char **argv) {
    long iters = argc > 1 ? atol(argv[1]) : 2000;
    enum { MAXN = 6000 };
    static u8 in[MAXN], comp[MAXN * 4 + 8192], out[MAXN * 5], mut[MAXN * 4 + 8192];
    i64 st[8], sn;
    long okdec = 0;
    for (long it = 0; it < iters; it++) {
        i64 n = rnd() % MAXN + 1;
        gen(in, n);
        int algo = (int)(it % 10);
        i64 c = 0, cap = MAXN * 4 + 8192;
        int mb = 9 + rnd() % 8, wb = 12 + rnd() % 8;
        switch (algo) {
            case 0: c = bs_rle_compress(in, n, comp, cap, 0, 0, &sn, st); break;
            case 1: c = bs_lzw_compress(in, n, comp, cap, mb, 0, 0, &sn, st); break;
            case 2: c = bs_lz77_compress(in, n, comp, cap, wb, 8, 32, 0, 0, &sn, st); break;
            case 3: c = bs_arith_compress(in, n, comp, cap, rnd() % 3, 4, 10, 11 + rnd() % 5, 0, 0, &sn); break;
            case 4: c = bs_cm_compress(in, n, comp, cap, 16, rnd() % 2 ? 37 : 0, 0, 0, &sn); break;
            case 5: c = bs_la_compress(in, n, comp, cap, wb, 8, 32, 2, 0, 0, &sn, st); break;
            case 8: c = bs_sca_compress(in, n, comp, cap, 16, it % 3 ? 0 : 37, (int)(it / 9 % 2), 8, 2, 0, 0, &sn, st); break;
            case 9: c = bs_sca2_compress(in, n, comp, cap, 16, it % 3 ? 0 : 37, (int)(it / 10 % 2) | (it / 3 % 3 == 1 ? 0x30 : it / 3 % 3 == 2 ? 0x40 : 0), 8, 2, 0, 0, &sn, st); break;   /* SCA 2, 3 si 4 */
            default: c = 0;
        }
        if (algo < 6 || algo >= 8) {
            if (c < 0) { printf("eroare codare algo=%d: %lld\n", algo, (long long)c); return 1; }
            /* intai: drumul corect */
            i64 r = 0;
            for (int round = 0; round < (algo == 4 ? 2 : algo >= 8 ? 4 : 12); round++) {
                memcpy(mut, comp, (size_t)c);
                i64 mlen = c;
                if (round) {
                    int muts = 1 + rnd() % 6;
                    for (int m = 0; m < muts && mlen; m++) mut[rnd() % mlen] ^= (u8)(1 << (rnd() % 8));
                    if (rnd() % 3 == 0) mlen = rnd() % (mlen + 1);
                }
                i64 ol = round && rnd() % 2 ? (i64)(rnd() % (MAXN * 5)) : n;
                switch (algo) {
                    case 0: r = bs_rle_decompress(mut, mlen, out, ol); break;
                    case 1: r = bs_lzw_decompress(mut, mlen, out, ol, mb); break;
                    case 2: r = bs_lz77_decompress(mut, mlen, out, ol, wb); break;
                    case 3: { /* parametrii codarii nu sunt pastrati: decodam cu valori plauzibile */
                        r = bs_arith_decompress(mut, mlen, out, ol, rnd() % 3, 4, 10, 11 + rnd() % 5); break; }
                    case 4: r = bs_cm_decompress(mut, mlen, out, ol, 16, rnd() % 2 ? 37 : 0); break;
                    case 5: r = bs_la_decompress(mut, mlen, out, ol, wb); break;
                    case 8: r = bs_sca_decompress(mut, mlen, out, ol, 16, it % 3 ? 0 : 37, (int)(it / 9 % 2)); break;
                    case 9: r = bs_sca2_decompress(mut, mlen, out, ol, 16, it % 3 ? 0 : 37, (int)(it / 10 % 2) | (it / 3 % 3 == 1 ? 0x30 : it / 3 % 3 == 2 ? 0x40 : 0)); break;
                }
                if (round == 0 && algo != 3 && algo != 4) {
                    if (r != n || memcmp(in, out, (size_t)n)) { printf("reversibilitate esuata algo=%d n=%lld r=%lld\n", algo, (long long)n, (long long)r); return 1; }
                    okdec++;
                }
            }
        } else if (algo == 6) {
            i64 p = 0;
            if (bs_bwt_forward(in, n, comp, &p) != n) return 2;
            if (bs_bwt_inverse(comp, n, p, out) != n || memcmp(in, out, (size_t)n)) { printf("bwt\n"); return 1; }
            okdec++;
            comp[rnd() % n] ^= 1;
            bs_bwt_inverse(comp, n, (i64)(rnd() % (n + 3)) - 1, out);
        } else {
            i64 h = 4 + rnd() % 20, w = 4 + rnd() % 20, cc = 1 + rnd() % 3, f = 2 + rnd() % 3;
            i64 total = h * w * cc * f;
            if (total > MAXN) continue;
            signed char mv[4096];
            i64 nm = bs_mc_forward(in, f, cc, h, w, 4, 3, comp, mv);
            if (nm < 0) return 3;
            if (bs_mc_inverse(comp, f, cc, h, w, 4, mv, nm, out) != total || memcmp(in, out, (size_t)total)) { printf("mc\n"); return 1; }
            okdec++;
            for (int m = 0; m < 5 && nm; m++) mv[rnd() % nm] = (signed char)rnd();
            bs_mc_inverse(comp, f, cc, h, w, 4, mv, rnd() % (nm + 1), out);
            bs_med(in, total, comp, h, w * cc * f, 0);
        }
    }
    printf("OK: %ld iteratii, %ld decodari corecte verificate\n", iters, okdec);
    return 0;
}
