#!/usr/bin/env bash
# Reset-injection sweeps in QEMU (deterministic instruction counting).
#  A) mid-verify: one power loss at 10/50/90 % of the measured verify time.
#  B) brownout loop: power is cut every T ticks after each boot; finds the
#     shortest uninterrupted window in which verification can ever finish.
# Needs out/results_qemu.csv from run_qemu.sh (verify ticks per variant).
set -euo pipefail
cd "$(dirname "$0")"
# macOS has no `timeout`; coreutils installs it as gtimeout
TO=$(command -v timeout || command -v gtimeout || true)
W=${WOLFSSL:-../tools/wolfssl}
S=$W/wolfcrypt/src
CF="-mcpu=cortex-m4 -mthumb -mfloat-abi=soft -O2 -g -ffunction-sections -fdata-sections -DWOLFSSL_USER_SETTINGS -DPLAT_QEMU -Ifw -I$W -Wall -Wno-unused-function"
LD="-T fw/nrf52840.ld -nostartfiles -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs"
COMMON="fw/startup.c fw/platform.c fw/memtrack.c fw/bench.c $S/memory.c $S/wc_port.c $S/error.c $S/logging.c"
ED="-DVAR_ED25519 $S/ed25519.c $S/ge_operations.c $S/fe_operations.c $S/ge_low_mem.c $S/fe_low_mem.c $S/sha512.c $S/hash.c"
ML="-DVAR_MLDSA $S/wc_mldsa.c $S/sha3.c $S/hash.c $S/sha256.c"
LM="-DVAR_LMS $S/wc_lms.c $S/wc_lms_impl.c $S/sha256.c $S/hash.c"
mkdir -p fw/build-reset out
OUT=out/reset_qemu.csv
echo "variant,mode,param_ticks,param_frac,boots,result,wasted_ticks" > "$OUT"

# variant name | extra defines | sources | csv key "variant,alg,param" for verify ticks
CONFIGS=(
  "ed25519|-DVARIANT_NAME='\"ed25519\"'|$ED|ed25519,Ed25519,-"
  "mldsa44_smallmem|-DMLDSA_MEM=1 -DVARIANT_NAME='\"mldsa44_smallmem\"'|$ML|mldsa44_smallmem,ML-DSA-44,-"
  "mldsa44_smallest|-DMLDSA_MEM=3 -DVARIANT_NAME='\"mldsa44_smallest\"'|$ML|mldsa44_smallest,ML-DSA-44,-"
  "lms_default_w8|-DVARIANT_NAME='\"lms_default_w8\"'|$LM|lms_default,LMS,L1H10W8"
)

run() { ${TO:+$TO 900} qemu-system-arm -M mps2-an386 -nographic -icount shift=0 \
          -semihosting-config enable=on,target=native -kernel "$1" 2>&1 | tr -d '\r' | grep '^RESET,'; }

for cfg in "${CONFIGS[@]}"; do
  IFS='|' read -r name defs srcs key <<< "$cfg"
  vt=$(grep "^$key," out/results_qemu.csv | cut -d, -f11)
  echo ">> $name  verify_ticks=$vt"
  for frac in 0.10 0.50 0.90; do
    at=$(awk -v v="$vt" -v f="$frac" 'BEGIN{printf "%d", v*f}')
    elf=fw/build-reset/${name}_mid_${frac}.elf
    eval arm-none-eabi-gcc $CF $defs -DRESET_MODE=1 -DRESET_COUNT=1 -DRESET_AT_TICKS=$at $COMMON $srcs $LD -o $elf
    r=$(run $elf)
    echo "$r"
    echo "$r" | awk -F, -v n="$name" -v t="$at" -v f="$frac" '{split($5,b,"=");split($6,c,"=");split($7,d,"=");print n",midverify,"t","f","b[2]","c[2]","d[2]}' >> "$OUT"
  done
  for frac in 0.90 0.99 1.01 1.10; do
    per=$(awk -v v="$vt" -v f="$frac" 'BEGIN{printf "%d", v*f}')
    elf=fw/build-reset/${name}_bo_${frac}.elf
    eval arm-none-eabi-gcc $CF $defs -DRESET_MODE=2 -DRESET_PERIOD=$per $COMMON $srcs $LD -o $elf
    r=$(run $elf)
    echo "$r"
    echo "$r" | awk -F, -v n="$name" -v t="$per" -v f="$frac" '{split($5,b,"=");split($6,c,"=");split($7,d,"=");print n",brownout,"t","f","b[2]","c[2]","d[2]}' >> "$OUT"
  done
done
cat "$OUT"
