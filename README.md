# RISC-V RV32I Pipeline Simulator (C++17)

Cycle-accurate simulator of a five-stage, in-order RV32I processor.

## Architecture

```mermaid
flowchart LR
    IF[IF: fetch] --> ID[ID: decode, read registers]
    ID --> EX[EX: ALU, branch]
    EX --> MEM[MEM: load, store]
    MEM --> WB[WB: write registers]
    EX -. forward from EX/MEM .-> EX
    MEM -. forward from MEM/WB .-> EX
    HZ{{Hazard unit}} -. stall .-> IF
    HZ -. bubble .-> EX
    EX -. taken: flush IF and ID .-> IF
```

## Features
- RV32I base instructions (FENCE is a no-op; ECALL and EBREAK stop the program)
- Forwarding from EX/MEM and MEM/WB, with a switch to turn it off
- Load-use stalls; branches predicted not taken and resolved in EX (2-cycle penalty)
- CPI, stall, flush, forward and branch statistics
- Per-cycle pipeline trace

## Build and run

    make
    ./rvsim programs/fib.hex
    ./rvsim programs/load_use.hex --trace
    ./rvsim programs/bubble_sort.hex --compare
    ./rvsim programs/sum.hex --regs

The result of a program is left in register a0 (x10).

To write a new program (needs clang, lld, llvm-objcopy):

    scripts/assemble.sh programs/my_program.s

## Results

| Program     | CPI with forwarding | CPI without |
|-------------|---------------------|-------------|
| sum         | 1.664               | 2.326       |
| fib         | 1.404               | 1.990       |
| bubble_sort | 1.646               | 2.299       |

CPI includes the 4 cycles needed to fill the pipeline. These programs are
loop-heavy, so most of the CPI above 1 comes from flushes on taken branches.

## Testing

    make test

- Directed tests with exact stall, flush and cycle counts
- 3000 random programs, run with forwarding on and off, compared against a
  separate non-pipelined executor (registers and memory must match)

Official `rv32ui` tests from
[riscv-tests](https://github.com/riscv-software-src/riscv-tests):

    git clone https://github.com/riscv-software-src/riscv-tests
    scripts/compliance.sh riscv-tests

42 tests pass in both modes (84 runs). `fence_i` is excluded because it needs
the Zifencei extension.

## Layout

| File | Contents |
|------|----------|
| `src/isa.hpp` | Decoder, ALU, branch logic |
| `src/machine.hpp` | Memory, registers, program loader |
| `src/pipeline.hpp` | Stages, latches, hazard and forwarding units |
| `src/functional.hpp` | Non-pipelined reference used by tests |

## Limitations
No CSRs, interrupts, privilege modes, extensions or caches. Memory is 1 MiB and
answers in one cycle. Self-modifying code is not supported. Branches have no
dynamic prediction.
