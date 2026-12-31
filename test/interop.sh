#!/usr/bin/env bash
# This app against WaveX's own TEXT code:
#   git clone https://github.com/uv32-wavex/wavex-uv32 /tmp/wavex-uv32
#   ./test/interop.sh /tmp/wavex-uv32/src/main.c [seed]
set -euo pipefail
MAIN=$(cd "$(dirname "$1")" && pwd)/$(basename "$1"); SEED=${2:-1}
cd "$(dirname "$0")"
OUT=${OUT:-$PWD/out}; mkdir -p "$OUT"
python3 ../gen_assets.py "$OUT/sms_assets.bin" "$OUT/sms_assets.h"
python3 - "$MAIN" > "$OUT/wavex_part.h" <<'PY'
import re, sys
src = open(sys.argv[1]).read()
for name in ("t_set_note t_common t_rx_restart t_modem_rx t_scramble t_sum t_transmit t_send_out "
             "t_end_send t_start_send t_take t_word t_modem_poll t_poll").split():
    m = re.search(r"^static (?:void|uint32_t) " + name + r"\([^;{]*\)[^\n;]*\n\{.*?^\}\n", src, re.S | re.M)
    if not m: sys.exit(f"{name} not found: has WaveX changed?")
    print(m.group(0))
PY
${CC:-cc} -std=gnu11 -Wall -Wno-unused -g -fsanitize=address,undefined -I"$OUT" -I. interop.c -o "$OUT/interop" -lpthread
"$OUT/interop" "$OUT/sms_assets.bin" "$SEED"
