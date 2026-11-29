#include "core/mmu.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "core/cartridge.h"

using gb::Mmu;

TEST(Mmu, WramReadsBackWhatWasWritten) {
    Mmu mmu;
    mmu.write(0xC000, 0x42);
    EXPECT_EQ(mmu.read(0xC000), 0x42);
}

TEST(Mmu, EchoRamMirrorsWram) {
    // Echo RAM E000-FDFF mirrors WRAM C000-DDFF (offset 0x2000)
    Mmu mmu;
    mmu.write(0xC123, 0xAB);
    EXPECT_EQ(mmu.read(0xE123), 0xAB);  // read through echo: 0xC123 + 0x2000

    mmu.write(0xE456, 0xCD);
    EXPECT_EQ(mmu.read(0xC456), 0xCD);  // write through echo
}

TEST(Mmu, RomIsReadOnly) {
    std::vector<std::uint8_t> rom(0x8000, 0x00);  // 32KB
    rom[0x0100] = 0x3C;

    Mmu mmu;
    mmu.loadRom(rom);
    mmu.write(0x0100, 0xFF);            // try to overwrite
    EXPECT_EQ(mmu.read(0x0100), 0x3C);  // must still be 0x3C
}

TEST(Mmu, VramAndExtRamAreSeparate) {
    Mmu mmu;
    mmu.write(0x9FFF, 0x11);
    mmu.write(0xA000, 0x22);
    EXPECT_EQ(mmu.read(0x9FFF), 0x11);
    EXPECT_EQ(mmu.read(0xA000), 0x22);
}

TEST(Mmu, HramAndIeAreSeparate) {
    Mmu mmu;
    mmu.write(0xFF80, 0x11);
    mmu.write(0xFFFE, 0x22);
    mmu.write(0xFFFF, 0x33);
    EXPECT_EQ(mmu.read(0xFF80), 0x11);
    EXPECT_EQ(mmu.read(0xFFFE), 0x22);
    EXPECT_EQ(mmu.read(0xFFFF), 0x33);
}

TEST(Mmu, Read16IsLittleEndian) {
    // Little-endian: low byte at addr, high byte at addr + 1
    // e.g. 0x1234 in memory:
    //   0xC000: 34  <- low byte first
    //   0xC001: 12  <- high byte second
    Mmu mmu;
    mmu.write(0xC000, 0x34);
    mmu.write(0xC001, 0x12);
    EXPECT_EQ(mmu.read16(0xC000), 0x1234);
}

TEST(Mmu, Write16IsLittleEndian) {
    Mmu mmu;
    mmu.write16(0xC000, 0xBEEF);
    EXPECT_EQ(mmu.read(0xC000), 0xEF);
    EXPECT_EQ(mmu.read(0xC001), 0xBE);
}

TEST(Mmu, EchoRamEndBoundary) {
    Mmu mmu;
    mmu.write(0xDDFF, 0x12);
    EXPECT_EQ(mmu.read(0xFDFF), 0x12);  // 0xFDFF - 0x2000 = 0xDDFF

    mmu.write(0xDE00, 0x12);
    mmu.write(0xFE00, 0x34);
    EXPECT_EQ(mmu.read(0xDE00), 0x12);  // WRAM not overide
    EXPECT_EQ(mmu.read(0xFE00), 0x34);  // OAM get right value
}

TEST(Mmu, Write16WrapsAroundAt0xFFFF) {
    std::vector<std::uint8_t> rom(0x8000, 0x00);

    Mmu mmu;
    mmu.loadRom(rom);
    mmu.write16(0xFFFF, 0xBEEF);
    EXPECT_EQ(mmu.read(0xFFFF), 0xEF);
    EXPECT_EQ(mmu.read(0x0000), 0x00);
}

namespace {

// MBC1 + RAM, 128 KiB ROM (8 banks), 8 KiB RAM
// First byte of each bank = bank number
gb::Cartridge makeMbc1Cartridge() {
    std::vector<std::uint8_t> rom(0x20000, 0x00);
    rom[0x0147] = 0x02;  // MBC1 + RAM
    rom[0x0148] = 0x02;  // 128 KiB
    rom[0x0149] = 0x02;  // 8 KiB RAM
    for (std::size_t bank = 0; bank < 8; ++bank) {
        rom[bank * 0x4000] = static_cast<std::uint8_t>(bank);
    }
    return gb::Cartridge(rom);
}

}  // namespace

TEST(Mmu, RomReadsAndBankWritesGoThroughCartridge) {
    Mmu mmu;
    mmu.insertCartridge(makeMbc1Cartridge());
    EXPECT_EQ(mmu.read(0x4000), 1);

    mmu.write(0x2000, 0x03);  // ROM write = MBC1 command
    EXPECT_EQ(mmu.read(0x4000), 3);
}

TEST(Mmu, ExternalRamGoesThroughCartridge) {
    Mmu mmu;
    mmu.insertCartridge(makeMbc1Cartridge());
    mmu.write(0xA000, 0x5A);
    EXPECT_EQ(mmu.read(0xA000), 0xFF);  // cartridge RAM disabled

    mmu.write(0x0000, 0x0A);  // enable RAM through MMU
    mmu.write(0xA000, 0x5A);
    EXPECT_EQ(mmu.read(0xA000), 0x5A);
}
