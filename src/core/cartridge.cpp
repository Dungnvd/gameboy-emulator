#include "core/cartridge.h"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace gb {

namespace {

std::size_t ramSizeFromCode(std::uint8_t code) {
    switch (code) {
        case 0x00:  // No RAM
        case 0x01:  // Unused
            return 0;
        case 0x02:
            return 0x2000;  // 8 KiB
        case 0x03:
            return 0x8000;  // 32 KiB (4 banks of 8 KiB)
        case 0x04:
            return 0x20000;  // 128 KiB (16 banks of 8 KiB)
        case 0x05:
            return 0x10000;  // 64 KiB (8 banks of 8 KiB)
        default:
            throw std::runtime_error("Unknown RAM size code");
    }
}
}  // namespace

Cartridge::Cartridge(std::vector<std::uint8_t> rom) : rom_(std::move(rom)) {
    if (rom_.size() < 0x0150) {
        throw std::runtime_error("ROM too small: header ends at 0x014F");
    }

    // Title: up to 16 bytes, stops at first 0x00 (padding)
    for (std::size_t addr = 0x0134; addr <= 0x0143 && rom_[addr] != 0x00; ++addr) {
        header_.title += static_cast<char>(rom_[addr]);
    }

    header_.type = rom_[0x0147];
    if (header_.type > 0x03) {
        throw std::runtime_error("Unsupported cartridge type (only ROM ONLY and MBC1)");
    }

    const std::uint8_t romCode = rom_[0x0148];
    if (romCode > 0x08) {
        throw std::runtime_error("Unknown ROM size code");
    }

    header_.romSize = static_cast<std::size_t>(0x8000) << romCode;  // 32 KiB << code

    header_.ramSize = ramSizeFromCode(rom_[0x0149]);
    ram_.resize(header_.ramSize, 0x00);

    // Header checksum: x = x - byte - 1 over 0x0134-0x014C, keep low 8 bits
    std::uint8_t checksum = 0;
    for (std::size_t addr = 0x0134; addr <= 0x014C; ++addr) {
        checksum = static_cast<std::uint8_t>(checksum - rom_[addr] - 1);
    }
    header_.checksumValid = (checksum == rom_[0x014D]);
}

std::uint8_t Cartridge::read(std::uint16_t addr) const {
    // ROM ONLY ignores register writes, so its registers keep their defaults
    // bank 0 at 0000-3FFF, bank 1 at 4000-7FFF, no RAM -> same code works for both types
    if (addr < 0x4000) {
        // 0000-3FFF: bank 0, MBC1 mode 1 maps bank (bank2 << 5) here instead
        const std::size_t bank = mode1_ ? (static_cast<std::size_t>(bank2_) << 5) : 0;
        return readRom(bank, addr);
    }

    if (addr < 0x8000) {
        // 4000-7FFF: switchable bank = bank2 (bits 6-5) | romBank (bits 4-0)
        const std::size_t bank = (static_cast<std::size_t>(bank2_) << 5) | romBank_;
        return readRom(bank, static_cast<std::uint16_t>(addr - 0x4000));
    }

    if (addr >= 0xA000 && addr < 0xC000 && ramEnabled_ && !ram_.empty()) {
        // External RAM
        return ram_[ramOffset(addr)];
    }

    return 0xFF;  // No RAM, RAM disabled or not a cartridge address: open bus
}

void Cartridge::write(std::uint16_t addr, std::uint8_t value) {
    if (!isMbc1()) {
        return;  // ROM ONLY: no registers, no RAM
    }

    if (addr < 0x2000) {
        ramEnabled_ = (value & 0x0F) == 0x0A;  // only low nibble matters
    } else if (addr < 0x4000) {
        romBank_ = static_cast<std::uint8_t>(value & 0x1F);  // 5 bits
        if (romBank_ == 0) {
            romBank_ = 1;  // bank 0 is already at 0000-3FFF
        }
    } else if (addr < 0x6000) {
        bank2_ = static_cast<std::uint8_t>(value & 0x03);  // 2 bits
    } else if (addr < 0x8000) {
        mode1_ = (value & 0x01) != 0;

    } else if (addr >= 0xA000 && addr < 0xC000 && ramEnabled_ && !ram_.empty()) {
        ram_[ramOffset(addr)] = value;
    }
}

std::uint8_t Cartridge::readRom(std::size_t bank, std::uint16_t offset) const {
    const std::size_t bankCount = header_.romSize / 0x4000;
    const std::size_t index = (bank & (bankCount - 1)) * 0x4000 + offset;
    return index < rom_.size() ? rom_[index] : 0xFF;  // file shorter than header says
}

std::size_t Cartridge::ramOffset(std::uint16_t addr) const {
    // RAM bank = 8 KiB. Mode 0 always uses RAM bank 0
    const std::size_t bank = mode1_ ? bank2_ : 0;
    return (bank * 0x2000 + (addr - 0xA000)) % ram_.size();
}

Cartridge Cartridge::fromFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Can't open ROM file: " + path);
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());

    return Cartridge(std::move(bytes));
}

}  // namespace gb
