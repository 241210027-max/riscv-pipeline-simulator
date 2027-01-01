#pragma once
// One instruction at a time, no pipeline. Used as the reference in tests.
#include "machine.hpp"

// Runs until ECALL or EBREAK. Returns the number of instructions executed.
inline uint64_t runFunctional(Machine& m, uint64_t limit = 10000000) {
    uint32_t pc = 0;
    for (uint64_t count = 1; count <= limit; ++count) {
        if (pc % 4) throw std::runtime_error("misaligned instruction address");
        const Instr in = decode(m.memory.read(pc, 4));
        if (in.op == Op::ILLEGAL) throw std::runtime_error("illegal instruction");
        if (in.isHalt()) return count;
        const uint32_t a = m.regs[in.rs1], b = m.regs[in.rs2];
        uint32_t result = execute(in, pc, a, b), target = pc + 4;
        redirects(in, pc, a, b, target);
        if (target % 4) throw std::runtime_error("misaligned jump target");
        if (in.isLoad()) result = m.access(in, result, b);
        else if (in.isStore()) m.access(in, result, b);
        if (in.writesRd) m.regs[in.rd] = result;
        pc = target;
    }
    throw std::runtime_error("instruction limit reached");
}
