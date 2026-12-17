#!/usr/bin/env bash
# Runs every firmware variant in QEMU (Cortex-M4, mps2-an386) with deterministic
# instruction counting and writes out/results_qemu.csv.
# insns = systicks * INSN_PER_TICK (calibrated by the CAL line of each run).
set -euo pipefail
cd "$(dirname "$0")"
# macOS has no `timeout`; coreutils installs it as gtimeout
TO=$(command -v timeout || command -v gtimeout || true)
OUT=out/results_qemu.csv
mkdir -p out
echo "variant,alg,param,ok,neg_rejected,stack_peak_B,heap_peak_B,heap_calls,key_struct_B,dwt_cycles,systicks,insn_per_tick,insns" > "$OUT"
for elf in fw/build-qemu/*.elf; do
  log=$(${TO:+$TO 600} qemu-system-arm -M mps2-an386 -nographic -icount shift=0 \
        -semihosting-config enable=on,target=native -kernel "$elf" 2>&1 | tr -d '\r')
  cal=$(echo "$log" | sed -n 's/^CAL,loop_insns=\([0-9]*\),systicks=\([0-9]*\)$/\1 \2/p')
  ipt=$(echo "$cal" | awk '{printf "%.3f", $1/$2}')
  echo "$log" | grep '^R,' | sed 's/^R,//' | while IFS=, read -r v a p ok neg st hp hc ks dwt tk; do
    ins=$(awk -v t="${tk:-0}" -v i="$ipt" 'BEGIN{printf "%.0f", t*i}')
    echo "$v,$a,$p,$ok,$neg,$st,$hp,$hc,$ks,$dwt,${tk:-0},$ipt,$ins" >> "$OUT"
  done
  echo "$log" | grep -q 'DONE all_ok=1' || echo "WARNING: $elf did not finish cleanly" >&2
done
cat "$OUT"
