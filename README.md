# LMS/HSS parameter selection for SUIT firmware updates under intermittent power

Code and result tables for the article:

> A. G. Eker, "Kısıtlı IoT cihazlarında LMS/HSS tabanlı firmware güncellemeleri için enerji farkındalıklı ve kesintisiz çalışma kısıtlı parametre seçimi: emülasyon ve simülasyon tabanlı bir değerlendirme", *Pamukkale Üniversitesi Mühendislik Bilimleri Dergisi* (submitted).

The study is based entirely on emulation and simulation; it contains no measurements on real hardware.

## Contents

| Path | What it is |
|---|---|
| `fw/` | Bare-metal Cortex-M4 benchmark firmware (wolfCrypt LMS/HSS, ML-DSA-44, Ed25519 verification; stack painting, counting heap allocator, SysTick timing) |
| `host/` | Host programs that generate keys, signatures and test vectors for the firmware |
| `build_all.sh`, `run_qemu.sh`, `run_reset_qemu.sh`, `run_lms_sweep.sh` | Build the firmware and run it in QEMU (`mps2-an386`, `-icount shift=0`); emulated-reset tests; the 41-set LMS/HSS sweep (30 signatures per set) |
| `setup_mac.sh` | One-time toolchain setup on macOS (QEMU, arm-none-eabi-gcc, wolfSSL v5.9.4-stable) |
| `renode/` | Optional Renode script for the nRF52840 model |
| `sweep_sets.csv` | The LMS/HSS parameter sets that were measured |
| `sim3.py` | Transfer simulator: CoAP Block2 over IEEE 802.15.4/6LoWPAN, LoRaWAN SCHC and FUOTA; Bernoulli and Gilbert–Elliott loss; radio energy models A1 and A2 |
| `sim4.py` | Analytic verification-cost model (SHA-256 compression count), burst-length runs, ML-DSA size comparison, fixed (PM-S) and random (PM-R) power-window models |
| `out/` | All result tables (CSV) used in the article |

## Reproducing

1. Toolchain: `./setup_mac.sh` (macOS) or install `qemu-system-arm`, `arm-none-eabi-gcc` and clone wolfSSL v5.9.4-stable to `../tools/wolfssl` (or set `WOLFSSL=/path/to/wolfssl`).
2. Emulation: `./build_all.sh && ./run_qemu.sh && ./run_reset_qemu.sh`, then `JOBS=2 NSIG=30 ./run_lms_sweep.sh`.
3. Simulation: Python 3 with NumPy and pandas. `sim3.py` and `sim4.py` are modules; for example
   ```python
   import sim4
   sim4.load_fit()          # fit the cost model from out/lms_sweep_per_signature.csv
   sim4.transfer_runs()     # Monte Carlo transfer runs (10,000 per point)
   sim4.window_model()      # PM-S / PM-R window tables
   ```
   All random runs use fixed seeds.

wolfSSL is not included in this repository; it is fetched separately and is distributed under its own licence.

## Notes

- Times and energies are derived from instruction counts with an assumed CPI of 1.3 at 64 MHz and from datasheet currents; they are indicative, not measured.
- Assembly optimisations are disabled (`WOLFSSL_NO_ASM`).
- Resets are emulated with `AIRCR.SYSRESETREQ` in QEMU; they are not physical power losses.
