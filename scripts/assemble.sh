#!/bin/sh
# Builds a .hex program from an assembly file. Needs clang, lld and llvm-objcopy.
# usage: scripts/assemble.sh programs/sum.s
set -e
base=${1%.s}
clang --target=riscv32 -march=rv32i -mabi=ilp32 -nostdlib -fuse-ld=lld -Wl,-Ttext=0 -Wl,--no-relax -o "$base.elf" "$1"
llvm-objcopy -O binary "$base.elf" "$base.bin"
od -An -v -tx4 -w4 "$base.bin" | tr -d ' ' > "$base.hex"
rm "$base.elf" "$base.bin"
