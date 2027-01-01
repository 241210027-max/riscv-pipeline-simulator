#pragma once
// Cycle-accurate five-stage pipeline: IF -> ID -> EX -> MEM -> WB.
#include "machine.hpp"

struct PipelineStats {
    uint64_t cycles = 0, instructions = 0;
    uint64_t stalls = 0;      // bubbles inserted for data hazards
    uint64_t flushed = 0;     // slots discarded after a taken branch or jump
    uint64_t forwards = 0;    // operands supplied by forwarding
    uint64_t branches = 0, takenBranches = 0, jumps = 0;
    double cpi() const { return instructions ? double(cycles) / instructions : 0.0; }
};

class Pipeline {
public:
    Pipeline(Machine& machine, bool forwarding = true) : m_(machine), forwarding_(forwarding) {}

    void setTrace(bool on) { trace_ = on; }

    void run(uint64_t maxCycles = 50000000) {
        while (!halted_) {
            if (stats_.cycles >= maxCycles) throw std::runtime_error("cycle limit reached");
            step();
        }
    }

    // Simulates one clock cycle. Latches hold the values from the previous edge.
    void step() {
        ++stats_.cycles;
        if (trace_) printCycle();
        if (writeBack()) return;   // a halt stops younger instructions
        const Latch nextMemWb = memoryStage();
        bool redirect = false;
        uint32_t target = 0;
        const Latch nextExMem = executeStage(redirect, target);
        const Latch decoded = decodeStage();

        if (redirect) {               // predict not-taken: discard ID and IF
            ifId_ = Latch{};
            idEx_ = Latch{};
            pc_ = target;
            stats_.flushed += 2;
        } else if (hazard(decoded)) { // hold PC and IF/ID, send a bubble to EX
            idEx_ = Latch{};
            ++stats_.stalls;
        } else {
            idEx_ = decoded;
            ifId_ = fetchStage();
            pc_ += 4;
        }
        exMem_ = nextExMem;
        memWb_ = nextMemWb;
    }

    bool halted() const { return halted_; }
    const PipelineStats& stats() const { return stats_; }

private:
    struct Latch {
        bool valid = false;
        uint32_t pc = 0, word = 0;
        Instr in;
        uint32_t a = 0, b = 0;        // register operands
        uint32_t result = 0;          // ALU result or loaded value
        const char* fault = nullptr;  // raised only if the instruction reaches WB
    };

    Latch fetchStage() const {
        Latch f;
        f.valid = true;
        f.pc = pc_;
        if (pc_ % 4) f.fault = "misaligned instruction address";
        else {
            try { f.word = m_.memory.read(pc_, 4); }
            catch (const std::runtime_error&) { f.fault = "instruction fetch out of range"; }
        }
        return f;
    }

    Latch decodeStage() const {
        Latch d = ifId_;
        if (!d.valid || d.fault) return d;
        d.in = decode(d.word);
        if (d.in.op == Op::ILLEGAL) d.fault = "illegal instruction";
        d.a = m_.regs[d.in.rs1];   // WB has already written this cycle
        d.b = m_.regs[d.in.rs2];
        return d;
    }

    static bool reads(const Latch& consumer, const Latch& producer) {
        if (!producer.valid || !producer.in.writesRd) return false;
        const Instr& c = consumer.in;
        return (c.usesRs1 && c.rs1 == producer.in.rd) || (c.usesRs2 && c.rs2 == producer.in.rd);
    }

    // Must the instruction in ID wait? Called before the latches advance.
    bool hazard(const Latch& d) const {
        if (!d.valid || d.fault) return false;
        if (forwarding_) return idEx_.in.isLoad() && reads(d, idEx_);   // load-use
        return reads(d, idEx_) || reads(d, exMem_);
    }

    uint32_t forward(uint32_t reg, uint32_t fromRegisterFile) {
        if (!forwarding_ || reg == 0) return fromRegisterFile;
        // The younger producer (EX/MEM) takes priority over MEM/WB.
        for (const Latch* p : {&exMem_, &memWb_})
            if (p->valid && p->in.writesRd && p->in.rd == reg) {
                ++stats_.forwards;
                return p->result;
            }
        return fromRegisterFile;
    }

    Latch executeStage(bool& redirect, uint32_t& target) {
        Latch e = idEx_;
        if (!e.valid || e.fault) return e;
        if (e.in.usesRs1) e.a = forward(e.in.rs1, e.a);
        if (e.in.usesRs2) e.b = forward(e.in.rs2, e.b);
        e.result = execute(e.in, e.pc, e.a, e.b);
        if (e.in.isBranch()) ++stats_.branches;
        redirect = redirects(e.in, e.pc, e.a, e.b, target);
        if (redirect) {
            if (e.in.isBranch()) ++stats_.takenBranches;
            else ++stats_.jumps;
            if (target % 4) {
                e.fault = "misaligned jump target";
                redirect = false;
            }
        }
        return e;
    }

    Latch memoryStage() {
        Latch m = exMem_;
        if (!m.valid || m.fault) return m;
        if (m.in.isLoad()) m.result = m_.access(m.in, m.result, m.b);
        else if (m.in.isStore()) m_.access(m.in, m.result, m.b);
        return m;
    }

    bool writeBack() {
        const Latch& w = memWb_;
        if (!w.valid) return false;
        if (w.fault)
            throw std::runtime_error(std::string(w.fault) + " at pc " + std::to_string(w.pc));
        if (w.in.writesRd) m_.regs[w.in.rd] = w.result;
        ++stats_.instructions;
        halted_ = w.in.isHalt();
        return halted_;
    }

    static std::string label(const Latch& l) {
        if (!l.valid) return "-";
        const Instr in = decode(l.word);
        std::string op = in.op == Op::ILLEGAL ? "??" : name(in.op);
        // Register-immediate arithmetic: addi, slli, sltiu, ...
        if ((l.word & 0x7F) == 0x13 && in.op != Op::ILLEGAL)
            op = in.op == Op::SLTU ? "sltiu" : op + "i";
        char text[32];
        std::snprintf(text, sizeof text, "%s@%x", op.c_str(), l.pc);
        return text;
    }

    void printCycle() const {
        char inFetch[32];
        std::snprintf(inFetch, sizeof inFetch, "@%x", pc_);
        std::printf("cycle %4I64u | IF %-10s | ID %-12s | EX %-12s | MEM %-12s | WB %-12s\n",
                    static_cast<unsigned long long>(stats_.cycles), inFetch, label(ifId_).c_str(),
                    label(idEx_).c_str(), label(exMem_).c_str(), label(memWb_).c_str());
    }

    Machine& m_;
    bool forwarding_, halted_ = false, trace_ = false;
    uint32_t pc_ = 0;
    Latch ifId_, idEx_, exMem_, memWb_;
    PipelineStats stats_;
};
