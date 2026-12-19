/* mbe_synthesizeSpeechf - mbelib's synthesis (the same terms C1..C4, windows, random phases and noise), work30: every cosine of it is
   cos(phase + n * step), made by a rotating oscillator instead of a cosine per sample (a frame took 1.4 M cycles with a table
   cosine - over half of a 120 MHz core every 20 ms) */
/* the windows (mbelib's Ws, a cross fade of straight ramps): the previous frame (Ws[n + 160]) 1 for n 0..55, (105 - n) / 50 for
   56..104, 0 after; this frame (Ws[n]) 0 below 56, (n - 55) / 50 for 56..104, 1 from 105 - made in the loop (no table reads in the
   slow flash), only where it is not 0. These few run from the fast flash (.dvhot, link.ld group 2): most of a frame's time */
#if 0                                                             /* (the Dock kept these in its fast flash; an app has one slot) */
#define DVA_HOT __attribute__((section(".dvhot"), noinline))
#else
#define DVA_HOT
#endif
DVA_HOT static float dva_rnd(void) { s_rnd = s_rnd * 1664525u + 1013904223u; return (float)(s_rnd >> 8) * (1.0f / 16777216.0f); }
DVA_HOT static void dva_osc(float *out, int in, float A, float ph, float st)   /* out[n] += window(n) * A * cos(ph + n * st) */
{
    if (A == 0.0f) return;
    int n = in ? 56 : 0;
    ph += st * (float)n;
    float c = dva_cosf(ph), s = dva_cosf(ph - (float)(M_PI / 2.0)), dc = dva_cosf(st), ds = dva_cosf(st - (float)(M_PI / 2.0));
    float w = in ? 0.02f : 1.0f;
    for (; n < (in ? 160 : 105); n++) {
        out[n] += w * A * c;
        float c2 = c * dc - s * ds; s = s * dc + c * ds; c = c2;
        if ((n & 31) == 31) { float g = 1.5f - 0.5f * (c * c + s * s); c *= g; s *= g; }   /* keep it on the unit circle */
        if (n >= 55 && n < 104) w += in ? 0.02f : -0.02f;         /* the ramp 56..104, flat around it */
        else if (n == 104 && in) w = 1.0f;
    }
}
/* the unvoiced band: (sum over i of cos(w * n * (l + i * uvstep - uvoffset) + rph[i]) + noise) * window * A */
DVA_HOT static void dva_uv(float *out, int in, float A, float w, int l, const float *rph, int uvq, float uvstep, float uvoffset, float noise)
{
    for (int i = 0; i < uvq; i++) dva_osc(out, in, A, rph[i], w * ((float)l + (float)i * uvstep - uvoffset));
    if (noise > 0.0f) {
        float wn = in ? 0.0f : 1.0f;
        for (int n = 0; n < 160; n++) {                           /* every sample draws (mbelib's random sequence: the phases after it) */
            float r = 0; for (int i = 0; i < uvq; i++) r += dva_rnd();
            if (n >= 56 && n <= 104) wn = in ? (float)(n - 55) * 0.02f : (float)(105 - n) * 0.02f;
            else wn = (n < 56) == !in ? 1.0f : 0.0f;
            out[n] += wn * A * noise * r;
        }
    }
}
static void
mbe_synthesizeSpeechf (float *aout_buf, mbe_parms * cur_mp, mbe_parms * prev_mp, int uvquality)
{
    const int N = 160;
    float rphase[64], rphase2[64];
    float uvthreshold = (2700.0f * (float)M_PI) / 4000.0f, uvsine = 1.3591409f * (float)M_E, uvrand = 2.0f;
    if (uvquality < 1 || uvquality > 64) uvquality = 3;
    float qfactor = uvquality == 1 ? 1.0f / (float)M_E : logf((float)uvquality) / (float)uvquality;
    float uvstep = 1.0f / (float)uvquality, uvoffset = (uvstep * (float)(uvquality - 1)) / 2.0f;
    int numUv = 0;
    for (int l = 1; l <= cur_mp->L; l++) if (cur_mp->Vl[l] == 0) numUv++;
    float cw0 = cur_mp->w0, pw0 = prev_mp->w0;
    for (int n = 0; n < N; n++) aout_buf[n] = 0;
    int maxl;
    if (cur_mp->L > prev_mp->L) { maxl = cur_mp->L; for (int l = prev_mp->L + 1; l <= maxl; l++) { prev_mp->Ml[l] = 0; prev_mp->Vl[l] = 1; } }
    else { maxl = prev_mp->L; for (int l = cur_mp->L + 1; l <= maxl; l++) { cur_mp->Ml[l] = 0; cur_mp->Vl[l] = 1; } }
    for (int l = 1; l <= 56; l++) {
        cur_mp->PSIl[l] = prev_mp->PSIl[l] + ((pw0 + cw0) * ((float)(l * N) / 2.0f));
        cur_mp->PSIl[l] -= 2.0f * (float)M_PI * floorf(cur_mp->PSIl[l] / (2.0f * (float)M_PI));   /* bounded (the float would lose the fraction) */
        if (l <= cur_mp->L / 4) cur_mp->PHIl[l] = cur_mp->PSIl[l];
        else cur_mp->PHIl[l] = cur_mp->PSIl[l] + (((float)numUv * mbe_rand_phase()) / (float)cur_mp->L);
    }
    for (int l = 1; l <= maxl; l++) {
        float cw0l = cw0 * (float)l, pw0l = pw0 * (float)l;
        float uvA_c = uvsine * cur_mp->Ml[l] * qfactor, uvA_p = uvsine * prev_mp->Ml[l] * qfactor;
        float nz_c = cw0l > uvthreshold ? (cw0l - uvthreshold) * uvrand : 0.0f, nz_p = pw0l > uvthreshold ? (pw0l - uvthreshold) * uvrand : 0.0f;
        if (cur_mp->Vl[l] == 0 && prev_mp->Vl[l] == 1) {          /* voiced -> unvoiced */
            for (int i = 0; i < uvquality; i++) rphase[i] = mbe_rand_phase();
            dva_osc(aout_buf, 0, prev_mp->Ml[l], prev_mp->PHIl[l], pw0l);
            dva_uv(aout_buf, 1, uvA_c, cw0, l, rphase, uvquality, uvstep, uvoffset, nz_c);
        } else if (cur_mp->Vl[l] == 1 && prev_mp->Vl[l] == 0) {   /* unvoiced -> voiced */
            for (int i = 0; i < uvquality; i++) rphase[i] = mbe_rand_phase();
            dva_osc(aout_buf, 1, cur_mp->Ml[l], cur_mp->PHIl[l] - cw0l * (float)N, cw0l);
            dva_uv(aout_buf, 0, uvA_p, pw0, l, rphase, uvquality, uvstep, uvoffset, nz_p);
        } else if (cur_mp->Vl[l] == 1 || prev_mp->Vl[l] == 1) {   /* voiced */
            dva_osc(aout_buf, 0, prev_mp->Ml[l], prev_mp->PHIl[l], pw0l);
            dva_osc(aout_buf, 1, cur_mp->Ml[l], cur_mp->PHIl[l] - cw0l * (float)N, cw0l);
        } else {                                                  /* unvoiced */
            for (int i = 0; i < uvquality; i++) rphase[i] = mbe_rand_phase();
            for (int i = 0; i < uvquality; i++) rphase2[i] = mbe_rand_phase();
            dva_uv(aout_buf, 0, uvA_p, pw0, l, rphase, uvquality, uvstep, uvoffset, nz_p);
            dva_uv(aout_buf, 1, uvA_c, cw0, l, rphase2, uvquality, uvstep, uvoffset, nz_c);
        }
    }
}
