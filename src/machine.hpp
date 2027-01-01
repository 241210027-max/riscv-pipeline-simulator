#pragma once
// Memory and registers: the architectural state of the processor.
#include <array>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "isa.hpp"

class Memory {
public:
    explicit Memory(size_t size = 1 << 20) : bytes_(size, 0) {}

    // Little-endian. Misaligned data accesses are allowed.
    uint32_t read(uint32_t address, int count) const {
        check(address, count);
        uint32_t value = 0;
        for (int i = 0; i < count; ++i) value |= uint32_t(bytes_[address + i]) << (8 * i);
        return value;
    }

    void write(uint32_t address, uint32_t value, int count) {
        check(address, count);
        for (int i = 0; i < count; ++i) bytes_[address + i] = value >> (8 * i);
    }

    bool operator==(const Memory& other) const { return bytes_ == other.bytes_; }

private:
    void check(uint32_t address, int count) const {
        if (uint64_t(address) + count > bytes_.size())
            throw std::runtime_error("memory access out of range: " + std::to_string(address));
    }
    std::vector<uint8_t> bytes_;
};

struct Machine {
    Memory memory;
    std::array<uint32_t, 32> regs{};

    void loadWords(const std::vector<uint32_t>& words) {
        for (size_t i = 0; i < words.size(); ++i) memory.write(uint32_t(i * 4), words[i], 4);
    }

    // Performs a load or store. Returns the loaded value, if any.
    uint32_t access(const Instr& in, uint32_t address, uint32_t storeValue) {
        switch (in.op) {
            case Op::LB: return signExtend(memory.read(address, 1), 8);
            case Op::LH: return signExtend(memory.read(address, 2), 16);
            case Op::LW: return memory.read(address, 4);
            case Op::LBU: return memory.read(address, 1);
            case Op::LHU: return memory.read(address, 2);
            case Op::SB: memory.write(address, storeValue, 1); break;
            case Op::SH: memory.write(address, storeValue, 2); break;
            case Op::SW: memory.write(address, storeValue, 4); break;
            default: break;
        }
        return 0;
    }
};

// Program file: one 32-bit hexadecimal word per line, loaded at address 0.
inline std::vector<uint32_t> readHex(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<uint32_t> words;
    std::string token;
    while (in >> token) {
        if (token.size() > 8 || token.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            throw std::runtime_error("bad word in program: " + token);
        words.push_back(static_cast<uint32_t>(std::stoul(token, nullptr, 16)));
    }
    if (words.empty()) throw std::runtime_error("empty program: " + path);
    return words;
}
