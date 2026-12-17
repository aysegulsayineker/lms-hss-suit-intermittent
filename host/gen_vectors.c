/*
 * K1 Deney 1 - test vektoru ureteci (host).
 * ML-DSA-44 ve LMS/HSS icin anahtar ciftleri uretir, sabit bir mesaji imzalar,
 * imzayi host'ta dogrular ve firmware'in derleyecegi vectors.h dosyasini yazar.
 *
 * Mesaj: 128 bayt sabit desen. SUIT'te imzalanan COSE Sig_structure
 * (manifest ozeti dahil) bu buyukluk mertebesindedir; imaj kendisi imzalanmaz.
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/random.h>
#include <wolfssl/wolfcrypt/wc_mldsa.h>
#include <wolfssl/wolfcrypt/wc_lms.h>
#include <wolfssl/wolfcrypt/ed25519.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MSG_LEN 128
static byte msg[MSG_LEN];

static FILE* out;

static void emit(const char* name, const byte* b, word32 n)
{
    word32 i;
    fprintf(out, "static const unsigned char %s[%u] = {", name, n);
    for (i = 0; i < n; i++) {
        if (i % 16 == 0) fprintf(out, "\n  ");
        fprintf(out, "0x%02x,", b[i]);
    }
    fprintf(out, "\n};\n");
}

/* LMS private key state kept in RAM on the host (vector generation only). */
static byte lms_priv[HSS_MAX_PRIVATE_KEY_LEN];
static int wcb(const byte* p, word32 n, void* ctx)
{ (void)ctx; memcpy(lms_priv, p, n); return WC_LMS_RC_SAVED_TO_NV_MEMORY; }
static int rcb(byte* p, word32 n, void* ctx)
{ (void)ctx; memcpy(p, lms_priv, n); return WC_LMS_RC_READ_TO_MEMORY; }

static int do_lms(WC_RNG* rng, int levels, int height, int w, const char* tag)
{
    LmsKey key, vkey;
    byte pub[HSS_MAX_PUBLIC_KEY_LEN];
    byte* sig;
    word32 pubSz = sizeof(pub), sigSz = 0;
    char name[64];
    int ret;

    wc_LmsKey_Init(&key, NULL, INVALID_DEVID);
    if ((ret = wc_LmsKey_SetParameters(&key, levels, height, w)) != 0) return ret;
    wc_LmsKey_SetWriteCb(&key, wcb);
    wc_LmsKey_SetReadCb(&key, rcb);
    wc_LmsKey_SetContext(&key, NULL);
    if ((ret = wc_LmsKey_MakeKey(&key, rng)) != 0) return ret;
    wc_LmsKey_GetSigLen(&key, &sigSz);
    sig = (byte*)malloc(sigSz);
    if ((ret = wc_LmsKey_Sign(&key, sig, &sigSz, msg, MSG_LEN)) != 0) return ret;
    if ((ret = wc_LmsKey_ExportPubRaw(&key, pub, &pubSz)) != 0) return ret;

    /* host-side check with a fresh verify-only key */
    wc_LmsKey_Init(&vkey, NULL, INVALID_DEVID);
    wc_LmsKey_SetParameters(&vkey, levels, height, w);
    if ((ret = wc_LmsKey_ImportPubRaw(&vkey, pub, pubSz)) != 0) return ret;
    if ((ret = wc_LmsKey_Verify(&vkey, sig, sigSz, msg, MSG_LEN)) != 0) return ret;

    fprintf(out, "/* LMS/HSS L%d H%d W%d: pub %u B, sig %u B */\n",
            levels, height, w, pubSz, sigSz);
    snprintf(name, sizeof(name), "%s_pub", tag); emit(name, pub, pubSz);
    snprintf(name, sizeof(name), "%s_sig", tag); emit(name, sig, sigSz);
    printf("LMS L%d H%d W%d  pub=%u sig=%u  host-verify OK\n",
           levels, height, w, pubSz, sigSz);
    free(sig);
    wc_LmsKey_Free(&vkey);
    wc_LmsKey_Free(&key);
    return 0;
}

static int do_mldsa(WC_RNG* rng)
{
    wc_MlDsaKey* key = (wc_MlDsaKey*)malloc(sizeof(wc_MlDsaKey));
    byte pub[1312];
    byte sig[2420];
    word32 pubSz = sizeof(pub), sigSz = sizeof(sig);
    int res = 0, ret;

    wc_MlDsaKey_Init(key, NULL, INVALID_DEVID);
    wc_MlDsaKey_SetParams(key, WC_ML_DSA_44);
    if ((ret = wc_MlDsaKey_MakeKey(key, rng)) != 0) return ret;
    if ((ret = wc_MlDsaKey_SignCtx(key, NULL, 0, sig, &sigSz, msg, MSG_LEN, rng)) != 0) return ret;
    if ((ret = wc_MlDsaKey_ExportPubRaw(key, pub, &pubSz)) != 0) return ret;
    if ((ret = wc_MlDsaKey_VerifyCtx(key, sig, sigSz, NULL, 0, msg, MSG_LEN, &res)) != 0 || res != 1)
        return ret ? ret : -1;
    fprintf(out, "/* ML-DSA-44 (FIPS 204, pure, empty ctx): pub %u B, sig %u B */\n", pubSz, sigSz);
    emit("mldsa44_pub", pub, pubSz);
    emit("mldsa44_sig", sig, sigSz);
    printf("ML-DSA-44  pub=%u sig=%u  host-verify OK\n", pubSz, sigSz);
    wc_MlDsaKey_Free(key);
    free(key);
    return 0;
}


static int do_ed25519(WC_RNG* rng)
{
    ed25519_key key;
    byte pub[ED25519_PUB_KEY_SIZE], sig[ED25519_SIG_SIZE];
    word32 pubSz = sizeof(pub), sigSz = sizeof(sig);
    int res = 0, ret;
    wc_ed25519_init(&key);
    if ((ret = wc_ed25519_make_key(rng, ED25519_KEY_SIZE, &key)) != 0) return ret;
    if ((ret = wc_ed25519_sign_msg(msg, MSG_LEN, sig, &sigSz, &key)) != 0) return ret;
    if ((ret = wc_ed25519_export_public(&key, pub, &pubSz)) != 0) return ret;
    if ((ret = wc_ed25519_verify_msg(sig, sigSz, msg, MSG_LEN, &res, &key)) != 0 || res != 1)
        return ret ? ret : -1;
    fprintf(out, "/* Ed25519 (classical reference): pub %u B, sig %u B */\n", pubSz, sigSz);
    emit("ed25519_pub", pub, pubSz);
    emit("ed25519_sig", sig, sigSz);
    printf("Ed25519    pub=%u sig=%u  host-verify OK\n", pubSz, sigSz);
    wc_ed25519_free(&key);
    return 0;
}

int main(int argc, char** argv)
{
    WC_RNG rng;
    int i, ret;
    const char* path = argc > 1 ? argv[1] : "vectors.h";

    for (i = 0; i < MSG_LEN; i++) msg[i] = (byte)(i * 7 + 3);
    out = fopen(path, "w");
    if (!out) return 1;
    fprintf(out, "/* Generated by host/gen_vectors.c - do not edit. */\n"
                 "#ifndef K1_VECTORS_H\n#define K1_VECTORS_H\n#define MSG_LEN %d\n", MSG_LEN);
    emit("msg", msg, MSG_LEN);
    wc_InitRng(&rng);

    if ((ret = do_ed25519(&rng)) != 0) { printf("ed fail %d\n", ret); return 1; }
    if ((ret = do_mldsa(&rng)) != 0) { printf("mldsa fail %d\n", ret); return 1; }
    if ((ret = do_lms(&rng, 1, 10, 2, "lms_l1h10w2")) != 0) { printf("lms fail %d\n", ret); return 1; }
    if ((ret = do_lms(&rng, 1, 10, 4, "lms_l1h10w4")) != 0) { printf("lms fail %d\n", ret); return 1; }
    if ((ret = do_lms(&rng, 1, 10, 8, "lms_l1h10w8")) != 0) { printf("lms fail %d\n", ret); return 1; }
    if ((ret = do_lms(&rng, 2, 10, 8, "lms_l2h10w8")) != 0) { printf("lms fail %d\n", ret); return 1; }

    fprintf(out, "#endif\n");
    fclose(out);
    wc_FreeRng(&rng);
    return 0;
}
