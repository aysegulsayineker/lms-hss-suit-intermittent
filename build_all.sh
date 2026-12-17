#!/usr/bin/env bash
# Generates test vectors on the host, then builds all firmware variants
# for QEMU (build-qemu/) and nRF52840/Renode (build/).
set -euo pipefail
cd "$(dirname "$0")"
W=$(cd "${WOLFSSL:-../tools/wolfssl}" && pwd)
S=$W/wolfcrypt/src
echo "wolfSSL: $W ($(git -C "$W" describe --tags 2>/dev/null || echo unknown))"
cc -O2 -DWOLFSSL_USER_SETTINGS -Ihost -I"$W" host/gen_vectors.c \
  $S/wc_mldsa.c $S/wc_lms.c $S/wc_lms_impl.c $S/sha256.c $S/sha3.c $S/sha.c $S/sha512.c \
  $S/random.c $S/memory.c $S/wc_port.c $S/error.c $S/logging.c $S/hash.c \
  $S/ed25519.c $S/ge_operations.c $S/fe_operations.c -o host/gen_vectors
./host/gen_vectors fw/vectors.h
make -C fw clean >/dev/null
make -C fw -j4 WOLFSSL="$W" >/dev/null
make -C fw -j4 WOLFSSL="$W" PLAT=QEMU >/dev/null
cat fw/build/sizes.txt
