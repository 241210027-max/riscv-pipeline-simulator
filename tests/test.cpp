// Unit tests for hazards and timing, plus random differential tests.
#include <cassert>
#include <iostream>
#include <random>
#include "../src/functional.hpp"
#include "../src/pipeline.hpp"

// Minimal instruction encoders.
static uint32_t R(int f7, int rs2, int rs1, int f3, int rd) {
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | 0x33;
}
static uint32_t I(int imm, int rs1, int f3, int rd, int opcode = 0x13) {
    return (uint32_t(imm) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | opcode;
}
static uint32_t S(int imm, int rs2, int rs1, int f3) {
    return (uint32_t(imm >> 5) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) |
           ((imm & 31) << 7) | 0x23;
}
static uint32_t B(int imm, int rs2, int rs1, int f3) {
    const uint32_t u = imm;
    return (((u >> 12) & 1) << 31) | (((u >> 5) & 63) << 25) | (rs2 << 20) | (rs1 << 15) |
           (f3 << 12) | (((u >> 1) & 15) << 8) | (((u >> 11) & 1) << 7) | 0x63;
}
static const uint32_t ECALL = 0x73;

static PipelineStats run(const std::vector<uint32_t>& p, Machine& m, bool forwarding = true) {
    m.loadWords(p);
    Pipeline pipe(m, forwarding);
    pipe.run();
    const PipelineStats& s = pipe.stats();
    // Every cycle is accounted for: 4 to fill, then one per instruction or bubble.
    assert(s.cycles == s.instructions + 4 + s.stalls + s.flushed);
    return s;
}

static void timingTests() {
    {   // independent instructions: no stalls
        Machine m;
        auto s = run({I(1, 0, 0, 1), I(2, 0, 0, 2), ECALL}, m);
        assert(s.instructions == 3 && s.cycles == 7 && s.stalls == 0);
    }
    {   // back-to-back dependency: forwarded, or two stalls without forwarding
        const std::vector<uint32_t> p = {I(5, 0, 0, 1), R(0, 1, 1, 0, 2), ECALL};
        Machine a, b;
        auto on = run(p, a), off = run(p, b, false);
        assert(a.regs[2] == 10 && b.regs[2] == 10);
        assert(on.stalls == 0 && on.forwards == 2 && off.stalls == 2);
    }
    {   // load-use needs one stall even with forwarding
        Machine m;
        auto s = run({I(64, 0, 2, 1, 0x03), R(0, 1, 1, 0, 2), ECALL}, m);
        assert(s.stalls == 1);
    }
    {   // the newest value wins when two older instructions write the register
        Machine m;
        run({I(1, 0, 0, 1), I(2, 0, 0, 1), R(0, 0, 1, 0, 2), ECALL}, m);
        assert(m.regs[2] == 2);
    }
    {   // x0 is never written or forwarded
        Machine m;
        run({I(9, 0, 0, 0), R(0, 0, 0, 0, 1), ECALL}, m);
        assert(m.regs[0] == 0 && m.regs[1] == 0);
    }
    {   // taken branch flushes two instructions
        Machine m;
        auto s = run({B(12, 0, 0, 0), I(1, 0, 0, 1), I(1, 0, 0, 2), ECALL}, m);
        assert(m.regs[1] == 0 && m.regs[2] == 0 && s.flushed == 2 && s.takenBranches == 1);
    }
    {   // a store after ECALL must not reach memory
        Machine m;
        run({I(7, 0, 0, 1), ECALL, S(100, 1, 0, 2)}, m);
        assert(m.memory.read(100, 4) == 0);
    }
    {   // an illegal instruction that really executes is reported
        Machine m;
        bool threw = false;
        try { run({0xFFFFFFFF}, m); } catch (const std::runtime_error&) { threw = true; }
        assert(threw);
    }
}

// Random programs: the pipeline must finish in the same state as the reference.
static void randomTests() {
    std::mt19937 rng(2027);
    for (int trial = 0; trial < 3000; ++trial) {
        auto pick = [&](int n) { return int(rng() % n); };
        auto reg = [&] { return pick(6); };   // few registers: many hazards
        std::vector<uint32_t> p;
        for (int r = 1; r < 6; ++r) p.push_back(I(pick(4096) - 2048, 0, 0, r));
        p.push_back(I(1024, 0, 0, 10));       // x10 = data base address
        for (int i = 0; i < 60; ++i) {
            switch (pick(5)) {
                case 0: {
                    const int f3 = pick(8);
                    const int f7 = (f3 == 0 || f3 == 5) && pick(2) ? 0x20 : 0;
                    p.push_back(R(f7, reg(), reg(), f3, reg()));
                    break;
                }
                case 1: p.push_back(I(pick(4096) - 2048, reg(), 0, reg())); break;
                case 2: {
                    const int widths[] = {0, 1, 2, 4, 5};
                    p.push_back(I(pick(64), 10, widths[pick(5)], reg(), 0x03));
                    break;
                }
                case 3: p.push_back(S(pick(64), reg(), 10, pick(3))); break;
                default: {   // forward branch over up to three instructions
                    const int types[] = {0, 1, 4, 5, 6, 7};
                    const int skip = 1 + pick(3);
                    p.push_back(B(4 * (skip + 1), reg(), reg(), types[pick(6)]));
                    for (int k = 0; k < skip; ++k) p.push_back(I(1, reg(), 0, reg()));
                }
            }
        }
        p.push_back(ECALL);
        Machine reference;
        reference.loadWords(p);
        const uint64_t count = runFunctional(reference);
        for (bool forwarding : {true, false}) {
            Machine m;
            const PipelineStats s = run(p, m, forwarding);
            assert(s.instructions == count);
            assert(m.regs == reference.regs && m.memory == reference.memory);
        }
    }
}

int main() {
    timingTests();
    randomTests();
    std::cout << "all tests passed\n";
}
