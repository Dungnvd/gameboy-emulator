#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gb {

// Cartridge header: 0x0100-0x014F
// Ref: https://gbdev.io/pandocs/The_Cartridge_Header.html
struct CartridgeHeader {
    std::string title;           // 0x0134-0x0143, ASCII, padded with 0x00
    std::uint8_t type = 0;       // 0x0147: 0x00 = ROM ONLY, 0x01-0x03 = MBC1
    std::size_t romSize = 0;     // 0x0148: 32 KiB << code (bytes)
    std::size_t ramSize = 0;     // 0x0149: External RAM size (bytes)
    bool checksumValid = false;  // 0x014D matches checksum of 0x0134-0x014C
};

class Cartridge {
public:
    // Parse header from ROM bytes. Throws std::runtime_error on invalid / unsupported header
    explicit Cartridge(std::vector<std::uint8_t> rom);

    // Read whole file (binary) and parse it. Throws std::runtime_error if file can't be opened
    static Cartridge fromFile(const std::string& path);

    const CartridgeHeader& header() const { return header_; }
    const std::vector<std::uint8_t>& rom() const { return rom_; }

    // CPU access through cartridge mapper (ROM ONLY or MBC1)
    // 0x0000-0x7FFF: read ROM, write = MBC1 command. 0xA000-0xBFFF: external RAM
    std::uint8_t read(std::uint16_t addr) const;
    void write(std::uint16_t addr, std::uint8_t value);

private:
    bool isMbc1() const { return header_.type != 0x00; }  // constructor only accepts 0x00-0x03
    std::uint8_t readRom(std::size_t bank, std::uint16_t offset) const;
    std::size_t ramOffset(std::uint16_t addr) const;

    std::vector<std::uint8_t> rom_;
    CartridgeHeader header_;
    std::vector<std::uint8_t> ram_;  // external RAM (A000-BFFF), header_.ramSize bytes

    // MBC1 registers (written through 0x0000-0x7FFF)
    bool ramEnabled_ = false;   // 0000-1FFF: 0x?A enables
    std::uint8_t romBank_ = 1;  // 2000-3FFF: ROM bank bits 4-0 (never 0)
    std::uint8_t bank2_ = 0;    // 4000-5FFF: RAM bank, or ROM bank bits 6-5
    bool mode1_ = false;        // 6000-7FFF: false = mode 0, true = mode 1
};
}  // namespace gb
