/* Firmware wolfCrypt configuration. One library (wolfCrypt v5.9.4-stable)
 * for every algorithm; only the algorithm block and its memory options change
 * between variants. Selected with -DVAR_xxx from the Makefile.
 *
 * Fixed for ALL variants (so differences are attributable to the algorithm):
 *   - WOLFSSL_SMALL_STACK is OFF (wolfCrypt default): large temporaries stay on
 *     the stack rather than being moved to the heap.
 *   - verify-only builds, no RNG, no ASN.1, no assembly (portable C).
 *   - compiler flags come from the Makefile (-O2, -mcpu=cortex-m4 -mthumb). */
#ifndef K1_FW_USER_SETTINGS_H
#define K1_FW_USER_SETTINGS_H

#define WOLFCRYPT_ONLY
#define SINGLE_THREADED
#define NO_FILESYSTEM
#define NO_WRITEV
#define NO_DEV_RANDOM
#define WC_NO_RNG
#define NO_ASN
#define NO_RSA
#define NO_DH
#define NO_DSA
#define NO_MD5
#define NO_SHA
#define NO_OLD_TLS
#define NO_PWDBASED
#define NO_DES3
#define NO_AES
#define NO_HMAC
#define NO_PKCS12
#define WOLFSSL_NO_PEM
#define NO_ERROR_STRINGS
#define NO_SIG_WRAPPER
#define WOLFSSL_GENERAL_ALIGNMENT 4
#define TFM_TIMING_RESISTANT
#define WOLFSSL_NO_ASM
#define NO_CRYPT_TEST
#define NO_CRYPT_BENCHMARK
#define WOLFSSL_USER_IO

#if defined(VAR_ED25519)
    #define HAVE_ED25519
    #define HAVE_CURVE25519
    #define WOLFSSL_SHA512
    #define NO_ED25519_SIGN
    #define NO_ED25519_KEY_EXPORT
    #if defined(ED_SMALL)
        #define ED25519_SMALL
        #define CURVE25519_SMALL
    #endif

#elif defined(VAR_MLDSA)
    #define WOLFSSL_HAVE_MLDSA
    #define WOLFSSL_MLDSA_VERIFY_ONLY
    #define WOLFSSL_MLDSA_PUBLIC_KEY
    #define WOLFSSL_MLDSA_NO_ASN1
    #define WOLFSSL_NO_ML_DSA_65
    #define WOLFSSL_NO_ML_DSA_87
    #define WOLFSSL_SHA3
    #define WOLFSSL_SHAKE128
    #define WOLFSSL_SHAKE256
    /* MLDSA_MEM: 0 default, 1 VERIFY_SMALL_MEM, 2 +VERIFY_NO_MALLOC,
     *            3 +VERIFY_SMALLEST_MEM (with NO_MALLOC) */
    #if MLDSA_MEM >= 1
        #define WOLFSSL_MLDSA_VERIFY_SMALL_MEM
    #endif
    #if MLDSA_MEM >= 2
        #define WOLFSSL_MLDSA_VERIFY_NO_MALLOC
    #endif
    #if MLDSA_MEM >= 3
        #define WOLFSSL_MLDSA_VERIFY_SMALLEST_MEM
    #endif

#elif defined(VAR_LMS)
    #define WOLFSSL_HAVE_LMS
    #define WOLFSSL_WC_LMS
    #define WOLFSSL_LMS_VERIFY_ONLY
    #if defined(LMS_SMALL)
        #define WOLFSSL_WC_LMS_SMALL
    #endif
#endif

#endif
