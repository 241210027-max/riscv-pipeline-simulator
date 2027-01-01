#pragma once
// RV32I decoding and the operations shared by both simulators.
#include <cstdint>
#include <cstdio>
#include <string>

enum class Op {
    LUI, AUIPC, JAL, JALR,
    BEQ, BNE, BLT, BGE, BLTU, BGEU,
    LB, LH, LW, LBU, LHU, SB, SH, SW,
    ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND,
    FENCE, ECALL, EBREAK, ILLEGAL
};

struct Instr {
    Op op = Op::ILLEGAL;
    uint32_t rd = 0, rs1 = 0, rs2 = 0;
    int32_t imm = 0;
    bool usesRs1 = false, usesRs2 = false, writesRd = false, usesImm = false;

    bool isLoad() const { return op >= Op::LB && op <= Op::LHU; }
    bool isStore() const { return op >= Op::SB && op <= Op::SW; }
    bool isBranch() const { return op >= Op::BEQ && op <= Op::BGEU; }
    bool isHalt() const { return op == Op::ECALL || op == Op::EBREAK; }
};

inline int32_t signExtend(uint32_t value, int bits) {
    const uint32_t sign = 1u << (bits - 1);
    return static_cast<int32_t>((value ^ sign) - sign);
}

inline Instr decode(uint32_t w) {
    Instr in;
    const uint32_t opcode = w & 0x7F, f3 = (w >> 12) & 7, f7 = w >> 25;
    in.rd = (w >> 7) & 31;
    in.rs1 = (w >> 15) & 31;
    in.rs2 = (w >> 20) & 31;

    const int32_t immI = signExtend(w >> 20, 12);
    const int32_t immS = signExtend((f7 << 5) | in.rd, 12);
    const int32_t immB = signExtend(((w >> 31) << 12) | (((w >> 7) & 1) << 11) |
                                    (((w >> 25) & 63) << 5) | (((w >> 8) & 15) << 1), 13);
    const int32_t immU = static_cast<int32_t>(w & 0xFFFFF000u);
    const int32_t immJ = signExtend(((w >> 31) << 20) | (((w >> 12) & 255) << 12) |
                                    (((w >> 20) & 1) << 11) | (((w >> 21) & 1023) << 1), 21);

    // Which registers an instruction reads and writes, and where its immediate comes from.
    auto set = [&](Op op, bool rs1, bool rs2, bool rd, int32_t imm, bool usesImm) {
        in.op = op; in.usesRs1 = rs1; in.usesRs2 = rs2;
        in.writesRd = rd && in.rd != 0; in.imm = imm; in.usesImm = usesImm;
    };

    switch (opcode) {
        case 0x37: set(Op::LUI, false, false, true, immU, true); break;
        case 0x17: set(Op::AUIPC, false, false, true, immU, true); break;
        case 0x6F: set(Op::JAL, false, false, true, immJ, true); break;
        case 0x67: if (f3 == 0) set(Op::JALR, true, false, true, immI, true); break;
        case 0x63: {
            const Op t[] = {Op::BEQ, Op::BNE, Op::ILLEGAL, Op::ILLEGAL,
                            Op::BLT, Op::BGE, Op::BLTU, Op::BGEU};
            if (t[f3] != Op::ILLEGAL) set(t[f3], true, true, false, immB, false);
            break;
        }
        case 0x03: {
            const Op t[] = {Op::LB, Op::LH, Op::LW, Op::ILLEGAL,
                            Op::LBU, Op::LHU, Op::ILLEGAL, Op::ILLEGAL};
            if (t[f3] != Op::ILLEGAL) set(t[f3], true, false, true, immI, true);
            break;
        }
        case 0x23: {
            const Op t[] = {Op::SB, Op::SH, Op::SW};
            if (f3 < 3) set(t[f3], true, true, false, immS, true);
            break;
        }
        case 0x13:   // register-immediate arithmetic
        case 0x33: { // register-register arithmetic
            const bool imm = opcode == 0x13;
            const Op t[] = {Op::ADD, Op::SLL, Op::SLT, Op::SLTU, Op::XOR, Op::SRL, Op::OR, Op::AND};
            Op op = t[f3];
            const bool shift = f3 == 1 || f3 == 5;
            if (!imm || shift) {   // funct7 must be valid
                if (f7 == 0x20 && f3 == 5) op = Op::SRA;
                else if (f7 == 0x20 && f3 == 0 && !imm) op = Op::SUB;
                else if (f7 != 0) break;
            }
            set(op, true, !imm, true, shift ? static_cast<int32_t>(in.rs2) : immI, imm);
            break;
        }
        case 0x0F: if (f3 == 0) set(Op::FENCE, false, false, false, 0, false); break;
        case 0x73:
            if (w == 0x00000073) set(Op::ECALL, false, false, false, 0, false);
            else if (w == 0x00100073) set(Op::EBREAK, false, false, false, 0, false);
            break;
    }
    return in;
}

// ALU result. For loads and stores this is the effective address.
inline uint32_t execute(const Instr& in, uint32_t pc, uint32_t a, uint32_t rs2) {
    const uint32_t b = in.usesImm ? static_cast<uint32_t>(in.imm) : rs2;
    switch (in.op) {
        case Op::LUI: return b;
        case Op::AUIPC: return pc + b;
        case Op::JAL: case Op::JALR: return pc + 4;
        case Op::SUB: return a - b;
        case Op::SLL: return a << (b & 31);
        case Op::SLT: return static_cast<int32_t>(a) < static_cast<int32_t>(b);
        case Op::SLTU: return a < b;
        case Op::XOR: return a ^ b;
        case Op::SRL: return a >> (b & 31);
        case Op::SRA: return static_cast<uint32_t>(static_cast<int32_t>(a) >> (b & 31));
        case Op::OR: return a | b;
        case Op::AND: return a & b;
        default: return a + b;   // ADD and address calculation
    }
}

// True if the instruction changes the flow of control; sets the target.
inline bool redirects(const Instr& in, uint32_t pc, uint32_t a, uint32_t b, uint32_t& target) {
    const auto sa = static_cast<int32_t>(a), sb = static_cast<int32_t>(b);
    bool taken = false;
    switch (in.op) {
        case Op::JAL: taken = true; break;
        case Op::JALR: target = (a + in.imm) & ~1u; return true;
        case Op::BEQ: taken = a == b; break;
        case Op::BNE: taken = a != b; break;
        case Op::BLT: taken = sa < sb; break;
        case Op::BGE: taken = sa >= sb; break;
        case Op::BLTU: taken = a < b; break;
        case Op::BGEU: taken = a >= b; break;
        default: break;
    }
    if (taken) target = pc + in.imm;
    return taken;
}

inline std::string name(Op op) {
    static const char* names[] = {
        "lui", "auipc", "jal", "jalr", "beq", "bne", "blt", "bge", "bltu", "bgeu",
        "lb", "lh", "lw", "lbu", "lhu", "sb", "sh", "sw",
        "add", "sub", "sll", "slt", "sltu", "xor", "srl", "sra", "or", "and",
        "fence", "ecall", "ebreak", "illegal"};
    return names[static_cast<int>(op)];
}
