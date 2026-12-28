#!/bin/sh
# Build the stage 3 bridge record test pack against the open-field tools and the open-xy toolchain.
# Set OPEN_FIELD, OPEN_XY and TOOLCHAIN in local.env (as h1levels does).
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

mkdir -p "$WORK/open-field/open-xy/local/toolchain" "$WORK/s3test"
rsync -a --chmod=u+w --delete --exclude build --exclude out --exclude out-set --exclude open-xy --exclude .git "$OF/" "$WORK/open-field/"
mkdir -p "$WORK/open-field/open-xy/local/toolchain"
rsync -a --delete --exclude __pycache__ "$XY/tooling/" "$WORK/open-field/open-xy/tooling/"
ln -sfn "$TC" "$WORK/open-field/open-xy/local/toolchain/bin"

cp "$ROOT/s3test.cpp" "$ROOT/recipe.json" "$WORK/s3test/"
cd "$WORK/open-field"
python3 -I tools/pack_build.py card --recipe ../s3test/recipe.json --out ../s3test/s3test_card.s
mkdir -p "$ROOT/out"
rm -f "$ROOT/out/s3test.pack"
python3 -I tools/pack_build.py build3 \
  --recipe ../s3test/recipe.json \
  --profile profiles/op1f-1.7.3.json \
  --out "$ROOT/out/s3test.pack"
python3 -I tools/pack_build.py check --pack "$ROOT/out/s3test.pack" | tee "$WORK/check.txt"
if grep '^wants:' "$WORK/check.txt" | grep -q '___'; then
  echo "the pack wants a library routine (a division?): the loader would refuse it" >&2
  rm -f "$ROOT/out/s3test.pack"
  exit 1
fi
echo "built $ROOT/out/s3test.pack"
