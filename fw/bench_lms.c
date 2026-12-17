/*
 * Asama 1 firmware: bir LMS/HSS setinin NSIG imzasini tek tek dogrular.
 * Her imza icin stack tepe, heap tepe ve komut sayisi (SysTick, kalibreli).
 * Ilk imzada ek olarak tek bit bozulmus imzanin reddedildigi kontrol edilir.
 * Cikti: S,tag,id,i,ok,stack_B,heap_B,systicks   ve   NEG,tag,rejected
 */
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/memory.h>
#include <wolfssl/wolfcrypt/wc_lms.h>
#include <string.h>
#include "platform.h"
#include "memtrack.h"
#include "set_vectors.h"

static unsigned char sigbuf[SIG_LEN];

static int __attribute__((noinline)) verify(const unsigned char* msg, const unsigned char* sig)
{
    LmsKey key;
    int ret = wc_LmsKey_Init(&key, NULL, INVALID_DEVID);
    if (ret == 0) ret = wc_LmsKey_SetLmsParm(&key, (enum wc_LmsParm)SET_ID);
    if (ret == 0) ret = wc_LmsKey_ImportPubRaw(&key, set_pub, sizeof(set_pub));
    if (ret == 0) ret = wc_LmsKey_Verify(&key, sig, SIG_LEN, msg, MSG_LEN);
    wc_LmsKey_Free(&key);
    return ret == 0;
}

int main(void)
{
    int i, ok, all = 1;
    uint32_t sp0, low;
    uint64_t t0, t1;

    plat_init();
    tick_init();
    wolfSSL_SetAllocators(mt_malloc, mt_free, mt_realloc);
    {
        uint64_t a = tick_now(), z;
        __asm volatile("ldr r0, =1000000\n1: nop\n subs r0, #1\n bne 1b" ::: "r0", "cc");
        z = tick_now();
        plat_printf("CAL,loop_insns=3000000,systicks=%lu\n", (unsigned long)(z - a));
    }
    plat_printf("KEY,%s,%d,keystruct=%u,sig=%u\n", SET_TAG, SET_ID, (unsigned)sizeof(LmsKey), (unsigned)SIG_LEN);

    for (i = 0; i < NSIG; i++) {
        stack_repaint();
        heap_reset();
        sp0 = stack_sp();
        t0 = tick_now();
        ok = verify(set_msg[i], set_sig[i]);
        t1 = tick_now();
        low = stack_low_water();
        all &= ok;
        plat_printf("S,%s,%d,%d,%d,%lu,%lu,%lu\n", SET_TAG, SET_ID, i, ok,
                    (unsigned long)(sp0 - low), (unsigned long)heap_peak_bytes(),
                    (unsigned long)(t1 - t0));
    }
    memcpy(sigbuf, set_sig[0], SIG_LEN);
    sigbuf[SIG_LEN / 2] ^= 1;
    plat_printf("NEG,%s,%d\n", SET_TAG, !verify(set_msg[0], sigbuf));
    plat_printf("DONE all_ok=%d\n", all);
    plat_exit();
    return 0;
}
