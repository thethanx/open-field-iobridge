#!/bin/sh
# Build the H1 bridge level test pack against the open-field tools and the open-xy toolchain.
# Set OPEN_FIELD, OPEN_XY and TOOLCHAIN in local.env (as h1probe does).
set -e
ROOT="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
[ -f "$ROOT/local.env" ] && . "$ROOT/local.env"
OF="${OPEN_FIELD:?set OPEN_FIELD (local.env)}"
XY="${OPEN_XY:?set OPEN_XY (local.env)}"
TC="${TOOLCHAIN:?set TOOLCHAIN (local.env)}"
WORK="$ROOT/.build"

for need in "$OF/tools" "$XY/tooling" "$TC/bfin-elf-g++"; do
  [ -e "$need" ] || { echo "missing: $need" >&2; exit 1; }
done

mkdir -p "$WORK/open-field/open-xy/local/toolchain" "$WORK/h1levels"
rsync -a --chmod=u+w --delete --exclude build --exclude out --exclude out-set --exclude open-xy --exclude .git "$OF/" "$WORK/open-field/"
mkdir -p "$WORK/open-field/open-xy/local/toolchain"
rsync -a --delete --exclude __pycache__ "$XY/tooling/" "$WORK/open-field/open-xy/tooling/"
ln -sfn "$TC" "$WORK/open-field/open-xy/local/toolchain/bin"

cp "$ROOT/h1levels.cpp" "$ROOT/recipe.json" "$WORK/h1levels/"
cd "$WORK/open-field"
python3 -I tools/pack_build.py card --recipe ../h1levels/recipe.json --out ../h1levels/h1levels_card.s
mkdir -p "$ROOT/out"
rm -f "$ROOT/out/h1levels.pack"
python3 -I tools/pack_build.py build3 \
  --recipe ../h1levels/recipe.json \
  --profile profiles/op1f-1.7.3.json \
  --out "$ROOT/out/h1levels.pack"
python3 -I tools/pack_build.py check --pack "$ROOT/out/h1levels.pack" | tee "$WORK/check.txt"
if grep '^wants:' "$WORK/check.txt" | grep -q '___'; then
  echo "the pack wants a library routine (a division?): the loader would refuse it" >&2
  rm -f "$ROOT/out/h1levels.pack"
  exit 1
fi
echo "built $ROOT/out/h1levels.pack"
