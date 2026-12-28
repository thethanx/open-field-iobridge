#!/bin/sh
# Build the H1 probe pack against the open-field tools and the open-xy toolchain.
# Set OPEN_FIELD, OPEN_XY and TOOLCHAIN in local.env (as loopback-op1f does).
# Before running with another candidate: fill profile.json (address, sum), h1probe_os.inc (stock callee) and STOCK_CALLEE below.
set -e
ROOT="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
BRIDGE="$(CDPATH= cd -- "$ROOT/.." && pwd)"
[ -f "$ROOT/local.env" ] && . "$ROOT/local.env"
OF="${OPEN_FIELD:?set OPEN_FIELD (local.env)}"
XY="${OPEN_XY:?set OPEN_XY (local.env)}"
TC="${TOOLCHAIN:?set TOOLCHAIN (local.env)}"
WORK="$ROOT/.build"
STOCK_CALLEE=0x11a0276c   # keep equal to the literals in h1probe_os.inc

if grep -q '0x00000000' "$ROOT/profile.json"; then
  echo "profile.json still holds the 0x00000000 placeholders: fill address and sum first" >&2
  exit 1
fi
hi=$(printf '0x%04x' $(( (STOCK_CALLEE >> 16) & 0xffff )))
lo=$(printf '0x%04x' $(( STOCK_CALLEE & 0xffff )))
if ! grep -q "P1.H = $hi" "$ROOT/h1probe_os.inc" || ! grep -q "P1.L = $lo" "$ROOT/h1probe_os.inc"; then
  echo "h1probe_os.inc must hold the stock callee as P1.H = $hi and P1.L = $lo (bfin-elf-as encodes P1.H = symbol as 0)" >&2
  exit 1
fi
for need in "$OF/tools" "$XY/tooling" "$TC/bfin-elf-g++"; do
  [ -e "$need" ] || { echo "missing: $need" >&2; exit 1; }
done

mkdir -p "$WORK/open-field/open-xy/local/toolchain" "$WORK/h1probe"
rsync -a --chmod=u+w --delete --exclude build --exclude out --exclude out-set --exclude open-xy --exclude .git "$OF/" "$WORK/open-field/"
mkdir -p "$WORK/open-field/open-xy/local/toolchain"
rsync -a --delete --exclude __pycache__ "$XY/tooling/" "$WORK/open-field/open-xy/tooling/"
ln -sfn "$TC" "$WORK/open-field/open-xy/local/toolchain/bin"

# The pack's sources, plus the host-tested probe core, in ../h1probe from the open-field copy.
cp "$ROOT/h1probe.cpp" "$ROOT/h1probe_pack.s" "$ROOT/h1probe_os.inc" "$ROOT/profile.json" "$ROOT/recipe.json" "$WORK/h1probe/"
cp "$BRIDGE/probe.cpp" "$BRIDGE/probe.hpp" "$WORK/h1probe/"
cp "$ROOT/h1probe_os.inc" "$WORK/open-field/h1probe_os.inc"   # .include "h1probe_os.inc" searches the assembler's cwd

cd "$WORK/open-field"
python3 -I tools/table_build.py --profile ../h1probe/profile.json --all
python3 -I tools/pack_build.py card --recipe ../h1probe/recipe.json --out ../h1probe/h1probe_card.s
mkdir -p "$ROOT/out"
rm -f "$ROOT/out/h1probe.pack"
python3 -I tools/pack_build.py build3 \
  --recipe ../h1probe/recipe.json \
  --profile ../h1probe/profile.json \
  --out "$ROOT/out/h1probe.pack"
python3 -I tools/pack_build.py check --pack "$ROOT/out/h1probe.pack" | tee "$WORK/check.txt"
if grep '^wants:' "$WORK/check.txt" | grep -q '___'; then
  echo "the pack wants a library routine (a division?): the loader would refuse it" >&2
  rm -f "$ROOT/out/h1probe.pack"
  exit 1
fi
echo "built $ROOT/out/h1probe.pack"
