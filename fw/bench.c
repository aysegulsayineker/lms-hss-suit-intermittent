/*
 * K1 Deney 1 - PQC imza dogrulama maliyeti (cihaz tarafi).
 *
 * Her olcum: anahtar yapisi init + acik anahtar import + dogrulama + free.
 * Anahtar yapisi olculen fonksiyonun yigitinda (stack) tutulur, boylece
 * stack tepe degerine dahildir; sizeof ayrica raporlanir.
 *
 * Cikti satirlari (CSV, "R," onekli):
 *  R,variant,alg,param,ok,neg_rejected,stack_peak_B,heap_peak_B,heap_calls,key_struct_B,dwt_cycles,systicks
 * Ayrica k1_mark(id) cagrilari emulatorde komut sayaci ile eslenir:
 *  id = 1000 + 10*test + 1 (dogrulama basi), +2 (sonu).
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/memory.h>
#include <string.h>
#include "platform.h"
#include "memtrack.h"
#include "vectors.h"

#if defined(VAR_ED25519)
    #include <wolfssl/wolfcrypt/ed25519.h>
#elif defined(VAR_MLDSA)
    #include <wolfssl/wolfcrypt/wc_mldsa.h>
#elif defined(VAR_LMS)
    #include <wolfssl/wolfcrypt/wc_lms.h>
#endif

#ifndef VARIANT_NAME
#define VARIANT_NAME "unknown"
#endif

/* Boot counter survives a CPU reset in the emulator (RAM not cleared) and a
 * warm reset on silicon; used by the reset-injection scenario. */
__attribute__((section(".noinit"))) static volatile uint32_t boot_magic, boot_count;

static unsigned char sigbuf[4700];

/* ---------- reset injection (power-loss emulation) ----------
 * RESET_MODE=1 "mid-verify": on boots 1..RESET_COUNT a timer fires
 *   RESET_AT_TICKS ticks after verification starts and forces a system reset
 *   (AIRCR.SYSRESETREQ, no cleanup), i.e. power is lost mid-verification.
 * RESET_MODE=2 "brownout loop": every boot is cut RESET_PERIOD ticks after
 *   reset, as on an energy-harvesting node whose capacitor lasts a fixed time.
 * Wasted ticks and boot count are kept in .noinit RAM across resets. */
#ifdef RESET_MODE
__attribute__((section(".noinit"))) static volatile uint32_t wasted_ticks;
static volatile int reset_armed;
#define SYST_CSR (*(volatile uint32_t*)0xE000E010)
#define SYST_RVR (*(volatile uint32_t*)0xE000E014)
#define SYST_CVR (*(volatile uint32_t*)0xE000E018)
#define AIRCR    (*(volatile uint32_t*)0xE000ED0C)
static void arm_reset(uint32_t ticks)
{
    reset_armed = 1;
    SYST_CSR = 0; SYST_RVR = ticks; SYST_CVR = 0; SYST_CSR = 0x7;
}
void SysTick_Handler(void)
{
    if (reset_armed) {
        wasted_ticks += SYST_RVR;
        AIRCR = 0x05FA0004u;          /* SYSRESETREQ */
        for (;;) { }
    }
}
#endif   /* writable copy for the negative test */

typedef int (*verify_fn)(const unsigned char* pub, unsigned pubLen,
                         const unsigned char* sig, unsigned sigLen, int param);

/* ---------------- algorithm wrappers ---------------- */
#if defined(VAR_ED25519)
#define KEY_STRUCT_SIZE sizeof(ed25519_key)
static int __attribute__((noinline)) v_ed25519(const unsigned char* pub, unsigned pubLen,
    const unsigned char* sig, unsigned sigLen, int param)
{
    ed25519_key key;
    int res = 0, ret;
    (void)param;
    wc_ed25519_init(&key);
    ret = wc_ed25519_import_public(pub, pubLen, &key);
    if (ret == 0) ret = wc_ed25519_verify_msg(sig, sigLen, msg, MSG_LEN, &res, &key);
    wc_ed25519_free(&key);
    return (ret == 0 && res == 1) ? 1 : 0;
}
#elif defined(VAR_MLDSA)
#define KEY_STRUCT_SIZE sizeof(wc_MlDsaKey)
static int __attribute__((noinline)) v_mldsa(const unsigned char* pub, unsigned pubLen,
    const unsigned char* sig, unsigned sigLen, int param)
{
    wc_MlDsaKey key;
    int res = 0, ret;
    (void)param;
    ret = wc_MlDsaKey_Init(&key, NULL, INVALID_DEVID);
    if (ret == 0) ret = wc_MlDsaKey_SetParams(&key, WC_ML_DSA_44);
    if (ret == 0) ret = wc_MlDsaKey_ImportPubRaw(&key, pub, pubLen);
    if (ret == 0) ret = wc_MlDsaKey_VerifyCtx(&key, sig, sigLen, NULL, 0, msg, MSG_LEN, &res);
    wc_MlDsaKey_Free(&key);
    return (ret == 0 && res == 1) ? 1 : 0;
}
#elif defined(VAR_LMS)
#define KEY_STRUCT_SIZE sizeof(LmsKey)
/* param encodes levels*100 + height... decoded below */
static int __attribute__((noinline)) v_lms(const unsigned char* pub, unsigned pubLen,
    const unsigned char* sig, unsigned sigLen, int param)
{
    LmsKey key;
    int ret;
    int levels = param / 1000, height = (param / 10) % 100, w = param % 10;
    ret = wc_LmsKey_Init(&key, NULL, INVALID_DEVID);
    if (ret == 0) ret = wc_LmsKey_SetParameters(&key, levels, height, w);
    if (ret == 0) ret = wc_LmsKey_ImportPubRaw(&key, pub, pubLen);
    if (ret == 0) ret = wc_LmsKey_Verify(&key, sig, sigLen, msg, MSG_LEN);
    wc_LmsKey_Free(&key);
    return ret == 0 ? 1 : 0;
}
#else
#define KEY_STRUCT_SIZE 0
#endif

/* ---------------- measurement harness ---------------- */
static int run_one(int idx, const char* alg, const char* param_s, verify_fn fn,
                   const unsigned char* pub, unsigned pubLen,
                   const unsigned char* sig, unsigned sigLen, int param)
{
    uint32_t sp0, low, c0, c1;
    uint64_t t0, t1;
    size_t hpk;
    unsigned hcalls;
    int ok, neg;

    /* positive run (measured) */
    stack_repaint();
    heap_reset();
    sp0 = stack_sp();
    c0 = cyc_now();
    t0 = tick_now();
    k1_mark(1000 + 10 * idx + 1);
    ok = fn(pub, pubLen, sig, sigLen, param);
    k1_mark(1000 + 10 * idx + 2);
    t1 = tick_now();
    c1 = cyc_now();
    low = stack_low_water();
    hpk = heap_peak_bytes();
    hcalls = heap_alloc_calls();

    /* negative run: flip one bit in the middle of the signature */
    memcpy(sigbuf, sig, sigLen);
    sigbuf[sigLen / 2] ^= 0x01;
    neg = !fn(pub, pubLen, sigbuf, sigLen, param);

    plat_printf("R,%s,%s,%s,%d,%d,%lu,%lu,%u,%u,%s%lu,%lu\n",
        VARIANT_NAME, alg, param_s, ok, neg,
        (unsigned long)(sp0 > low ? sp0 - low : 0),
        (unsigned long)hpk, hcalls, (unsigned)KEY_STRUCT_SIZE,
        (c1 - c0) ? "" : "na:", (unsigned long)(c1 - c0), (unsigned long)(t1 - t0));
    return ok && neg;
}

#ifdef RESET_MODE
static int verify_once(void)
{
#if defined(VAR_ED25519)
    return v_ed25519(ed25519_pub, sizeof(ed25519_pub), ed25519_sig, sizeof(ed25519_sig), 0);
#elif defined(VAR_MLDSA)
    return v_mldsa(mldsa44_pub, sizeof(mldsa44_pub), mldsa44_sig, sizeof(mldsa44_sig), 0);
#elif defined(VAR_LMS)
    return v_lms(lms_l1h10w8_pub, sizeof(lms_l1h10w8_pub), lms_l1h10w8_sig, sizeof(lms_l1h10w8_sig), 1108);
#else
    return 1;
#endif
}

static void reset_flow(void)
{
    int ok;
    if (boot_magic != 0x4B314B31u) { boot_magic = 0x4B314B31u; boot_count = 0; wasted_ticks = 0; }
    boot_count++;
#if RESET_MODE == 2
    if (boot_count > 40) {
        plat_printf("RESET,%s,mode=brownout,period_ticks=%lu,boots=%lu,result=STARVED,wasted_ticks=%lu\n",
            VARIANT_NAME, (unsigned long)RESET_PERIOD, (unsigned long)boot_count - 1,
            (unsigned long)wasted_ticks);
        plat_exit();
    }
    arm_reset(RESET_PERIOD);
    ok = verify_once();
#else
    if (boot_count <= RESET_COUNT) arm_reset(RESET_AT_TICKS);
    ok = verify_once();
#endif
    reset_armed = 0;
    SYST_CSR = 0;
#if RESET_MODE == 2
    plat_printf("RESET,%s,mode=brownout,period_ticks=%lu,boots=%lu,result=%s,wasted_ticks=%lu\n",
        VARIANT_NAME, (unsigned long)RESET_PERIOD, (unsigned long)boot_count,
        ok ? "ACCEPT" : "REJECT", (unsigned long)wasted_ticks);
#else
    plat_printf("RESET,%s,mode=midverify,at_ticks=%lu,boots=%lu,result=%s,wasted_ticks=%lu\n",
        VARIANT_NAME, (unsigned long)RESET_AT_TICKS, (unsigned long)boot_count,
        ok ? "ACCEPT" : "REJECT", (unsigned long)wasted_ticks);
#endif
    plat_exit();
}
#endif

int main(void)
{
    int all = 1;
    plat_init();
    cyc_init();
    wolfSSL_SetAllocators(mt_malloc, mt_free, mt_realloc);
#ifdef RESET_MODE
    reset_flow();
#endif
    tick_init();
    wolfSSL_SetAllocators(mt_malloc, mt_free, mt_realloc);

    if (boot_magic != 0x4B314B31u) { boot_magic = 0x4B314B31u; boot_count = 0; }
    boot_count++;

    plat_printf("K1 bench variant=%s boot=%lu stack_region=%lu\n", VARIANT_NAME,
                (unsigned long)boot_count, (unsigned long)stack_region_bytes());
    k1_mark(1);   /* boot complete */
    {   /* calibration: 3-instruction loop x 1e6 (subs/bne + nop) */
        uint64_t a = tick_now(), z;
        __asm volatile("ldr r0, =1000000\n1: nop\n subs r0, #1\n bne 1b" ::: "r0", "cc");
        z = tick_now();
        plat_printf("CAL,loop_insns=3000000,systicks=%lu\n", (unsigned long)(z - a));
    }

#if defined(VAR_ED25519)
    all &= run_one(0, "Ed25519", "-", v_ed25519, ed25519_pub, sizeof(ed25519_pub),
                   ed25519_sig, sizeof(ed25519_sig), 0);
#elif defined(VAR_MLDSA)
    all &= run_one(0, "ML-DSA-44", "-", v_mldsa, mldsa44_pub, sizeof(mldsa44_pub),
                   mldsa44_sig, sizeof(mldsa44_sig), 0);
#elif defined(VAR_LMS)
    all &= run_one(0, "LMS", "L1H10W2", v_lms, lms_l1h10w2_pub, sizeof(lms_l1h10w2_pub),
                   lms_l1h10w2_sig, sizeof(lms_l1h10w2_sig), 1102);
    all &= run_one(1, "LMS", "L1H10W4", v_lms, lms_l1h10w4_pub, sizeof(lms_l1h10w4_pub),
                   lms_l1h10w4_sig, sizeof(lms_l1h10w4_sig), 1104);
    all &= run_one(2, "LMS", "L1H10W8", v_lms, lms_l1h10w8_pub, sizeof(lms_l1h10w8_pub),
                   lms_l1h10w8_sig, sizeof(lms_l1h10w8_sig), 1108);
    all &= run_one(3, "HSS", "L2H10W8", v_lms, lms_l2h10w8_pub, sizeof(lms_l2h10w8_pub),
                   lms_l2h10w8_sig, sizeof(lms_l2h10w8_sig), 2108);
#else
    plat_printf("R,%s,none,-,1,1,0,0,0,0,na:0\n", VARIANT_NAME);
#endif

    k1_mark(9999);   /* all done */
    plat_printf("DONE all_ok=%d\n", all);
    plat_exit();
    return 0;
}
