/* Host (x86) build: generates keys and signatures used as test vectors. */
#ifndef K1_HOST_USER_SETTINGS_H
#define K1_HOST_USER_SETTINGS_H

#define WOLFCRYPT_ONLY
#define NO_ASN
#define NO_RSA
#define NO_DH
#define NO_DSA
#define NO_MD5
#define NO_OLD_TLS
#define NO_PWDBASED
#define NO_DES3
#define WOLFSSL_NO_PEM
#define HAVE_HASHDRBG
#define WOLFSSL_SHA3
#define WOLFSSL_SHAKE128
#define WOLFSSL_SHAKE256
#define WOLFSSL_HAVE_MLDSA
#define WOLFSSL_MLDSA_NO_ASN1
#define WOLFSSL_HAVE_LMS
#define WOLFSSL_WC_LMS
#define NO_ERROR_STRINGS
#define HAVE_ED25519
#define HAVE_CURVE25519
#define WOLFSSL_SHA512

#endif
