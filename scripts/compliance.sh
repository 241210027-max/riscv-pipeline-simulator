#!/bin/sh
# Runs the official rv32ui tests from github.com/riscv-software-src/riscv-tests.
# usage: scripts/compliance.sh path/to/riscv-tests
set -e
[ -d "$1/isa/rv32ui" ] || { echo "usage: $0 path/to/riscv-tests"; exit 2; }
out=$(mktemp -d)
pass=0; fail=0
for src in "$1"/isa/rv32ui/*.S; do
    t=$(basename "$src" .S)
    [ "$t" = fence_i ] && continue   # needs the Zifencei extension
    clang --target=riscv32 -march=rv32i -mabi=ilp32 -nostdlib -fuse-ld=lld -Wl,-Ttext=0 -Wl,--image-base=0 \
        -Wl,--no-relax -Iscripts -I"$1/isa/macros/scalar" -o "$out/$t.elf" "$src"
    llvm-objcopy -O binary "$out/$t.elf" "$out/$t.bin"
    od -An -v -tx4 -w4 "$out/$t.bin" | tr -d ' ' > "$out/$t.hex"
    for mode in "" --no-forwarding; do
        if ./rvsim "$out/$t.hex" $mode | grep -q '^a0 (x10)       0$'; then
            pass=$((pass + 1))
        else
            fail=$((fail + 1)); echo "FAIL $t $mode"
        fi
    done
done
rm -rf "$out"
echo "passed $pass, failed $fail"
[ "$fail" -eq 0 ]
