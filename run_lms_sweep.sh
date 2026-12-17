#!/usr/bin/env bash
# Asama 1: sweep_sets.csv'deki her LMS/HSS seti icin
#   host'ta anahtar + NSIG imza uret -> set basina firmware derle -> QEMU'da olc.
# Ciktilar: out/sweep/<tag>.log (ham), out/sweep_raw.csv (imza basina satir).
#   JOBS=2 NSIG=30 ./run_lms_sweep.sh
set -euo pipefail
cd "$(dirname "$0")"
TO=$(command -v timeout || command -v gtimeout || true)
W=$(cd "${WOLFSSL:-../tools/wolfssl}" && pwd)
S=$W/wolfcrypt/src
NSIG=${NSIG:-30}
JOBS=${JOBS:-2}
mkdir -p out/sweep host/build fw/build-sweep

# host generator (wolfCrypt with SHA-256/192 sets enabled)
if [ ! -x host/build/gen_set ]; then
  cc -O2 -DWOLFSSL_USER_SETTINGS -DWOLFSSL_LMS_SHA256_192 -Ihost -I"$W" host/gen_set.c \
     $S/wc_lms.c $S/wc_lms_impl.c $S/sha256.c $S/random.c $S/memory.c $S/wc_port.c \
     $S/error.c $S/logging.c $S/hash.c $S/sha.c $S/sha512.c $S/sha3.c -o host/build/gen_set
fi

one() {
  local tag=$1 id=$2
  local d=fw/build-sweep/$tag
  [ -s out/sweep/$tag.log ] && grep -q '^DONE' out/sweep/$tag.log && { echo "skip $tag"; return 0; }
  mkdir -p $d
  local t0=$(date +%s)
  ./host/build/gen_set $id $tag $d/set_vectors.h $NSIG > $d/gen.txt
  local t1=$(date +%s)
  arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -O2 -g -ffunction-sections -fdata-sections \
    -DWOLFSSL_USER_SETTINGS -DPLAT_QEMU -DVAR_LMS -DWOLFSSL_LMS_SHA256_192 -I$d -Ifw -I"$W" -Wall -Wno-unused-function \
    fw/startup.c fw/platform.c fw/memtrack.c fw/bench_lms.c $S/memory.c $S/wc_port.c $S/error.c $S/logging.c \
    $S/wc_lms.c $S/wc_lms_impl.c $S/sha256.c $S/hash.c \
    -T fw/nrf52840.ld -nostartfiles -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs -o $d/bench.elf
  ${TO:+$TO 1800} qemu-system-arm -M mps2-an386 -nographic -icount shift=0 \
    -semihosting-config enable=on,target=native -kernel $d/bench.elf 2>&1 | tr -d '\r' > out/sweep/$tag.log
  echo "$tag keygen+sign=$((t1-t0))s total=$(( $(date +%s)-t0 ))s $(grep -c '^S,' out/sweep/$tag.log) sigs $(grep '^DONE' out/sweep/$tag.log)"
}
export -f one
export W S NSIG TO

tail -n +2 sweep_sets.csv | awk -F, '{print $1" "$7}' | xargs -P "$JOBS" -n 2 bash -c 'one "$0" "$1"'

# collect
echo "tag,enum_id,i,ok,stack_B,heap_B,systicks,insn_per_tick,insns" > out/sweep_raw.csv
for f in out/sweep/*.log; do
  ipt=$(sed -n 's/^CAL,loop_insns=\([0-9]*\),systicks=\([0-9]*\)$/\1 \2/p' "$f" | awk '{printf "%.4f",$1/$2}')
  grep '^S,' "$f" | sed 's/^S,//' | awk -F, -v i="$ipt" 'BEGIN{OFS=","}{print $0,i,sprintf("%.0f",$7*i)}' >> out/sweep_raw.csv
done
grep -h '^NEG,' out/sweep/*.log | awk -F, 'BEGIN{print "tag,neg_rejected"}{print $2","$3}' > out/sweep_neg.csv
grep -h '^KEY,' out/sweep/*.log | sed 's/^KEY,//;s/keystruct=//;s/sig=//' | awk -F, 'BEGIN{print "tag,enum_id,keystruct_B,sig_B"}{print}' > out/sweep_key.csv
echo "rows: $(($(wc -l < out/sweep_raw.csv)-1))"
