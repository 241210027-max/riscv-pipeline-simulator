#include <iostream>
#include <cinttypes>
#include "pipeline.hpp"

const char* USAGE =
    "usage: rvsim <program.hex> [--no-forwarding] [--compare] [--trace] [--regs]\n";

PipelineStats run(const std::vector<uint32_t>& program, bool forwarding, bool trace, Machine& m) {
    m.loadWords(program);
    Pipeline p(m, forwarding);
    p.setTrace(trace);
    p.run();
    return p.stats();
}

void report(const PipelineStats& s) {
    std::printf("instructions   %" PRIu64 "\ncycles         %" PRIu64 "\nCPI            %.3f\n",
                s.instructions, s.cycles, s.cpi());

    std::printf("stall cycles   %" PRIu64 "\nflushed slots  %" PRIu64 "\nforwards       %" PRIu64 "\n",
                s.stalls, s.flushed, s.forwards);

    std::printf("branches       %" PRIu64 " (%" PRIu64 " taken)\njumps          %" PRIu64 "\n",
                s.branches, s.takenBranches, s.jumps);
}
int main(int argc, char** argv) {
    bool forwarding = true, compare = false, trace = false, regs = false;
    std::string path;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--no-forwarding") forwarding = false;
        else if (a == "--compare") compare = true;
        else if (a == "--trace") trace = true;
        else if (a == "--regs") regs = true;
        else if (path.empty() && a[0] != '-') path = a;
        else { std::cerr << USAGE; return 2; }
    }
    if (path.empty()) { std::cerr << USAGE; return 2; }

    try {
        const auto program = readHex(path);
        if (compare) {
            std::printf("forwarding   cycles   stalls   CPI\n");
            for (bool f : {true, false}) {
                Machine m;
                const PipelineStats s = run(program, f, false, m);
                std::printf("%-10s %8I64u %8I64u   %.3f\n", f ? "on" : "off",
                            static_cast<unsigned long long>(s.cycles),
                            static_cast<unsigned long long>(s.stalls), s.cpi());
            }
            return 0;
        }
        Machine m;
        report(run(program, forwarding, trace, m));
        std::printf("a0 (x10)       %d\n", static_cast<int32_t>(m.regs[10]));
        if (regs)
            for (int i = 0; i < 32; ++i)
                std::printf("x%-2d 0x%08x%s", i, m.regs[i], i % 4 == 3 ? "\n" : "   ");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
