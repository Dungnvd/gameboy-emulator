#include "core/cartridge.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using gb::Cartridge;

namespace {

// 32 KiB ROM filled with 0x00. Header fields are set per test
std::vector<std::uint8_t> makeRom(std::size_t size = 0x8000) {
    return std::vector<std::uint8_t>(size, 0x00);
}

void writeTitle(std::vector<std::uint8_t>& rom, const std::string& title) {
    for (std::size_t i = 0; i < title.size(); ++i) {
        rom[0x0134 + i] = static_cast<std::uint8_t>(title[i]);
    }
}
}  // namespace

TEST(CartridgeTest, ParsesTitleUpToFirstZeroByte) {
    auto rom = makeRom();
    writeTitle(rom, "CPU_INSTRS");  // 10 chars, rest of 0x0134-0x0143 stays 0x00
    const Cartridge cart(rom);
    EXPECT_EQ(cart.header().title, "CPU_INSTRS");
}

TEST(CartridgeTest, TitleUsesAllSixteenBytesWhenNotPadding) {
    auto rom = makeRom();
    writeTitle(rom, "ABCDEFGHIJKLMNOP");  // 0x0134-0x0143 full, 0x0144 is not title
    rom[0x0144] = 'X';
    const Cartridge cart(rom);
    EXPECT_EQ(cart.header().title, "ABCDEFGHIJKLMNOP");
}

TEST(CartridgeTest, ParsesCartridgeType) {
    auto rom = makeRom();
    rom[0x0147] = 0x01;
    const Cartridge cart(rom);
    EXPECT_EQ(cart.header().type, 0x01);
}

TEST(CartridgeTest, RomSizeIs32KiBShiftedByCode) {
    auto rom = makeRom();
    rom[0x0148] = 0x00;
    EXPECT_EQ(Cartridge(rom).header().romSize, 0x8000u);  // 32 KiB << 0

    rom[0x0148] = 0x01;
    EXPECT_EQ(Cartridge(rom).header().romSize, 0x10000u);  // 32 KiB << 1

    rom[0x0148] = 0x08;
    EXPECT_EQ(Cartridge(rom).header().romSize, 0x800000u);  // 32 KiB << 8
}

TEST(CartridgeTest, UnknownRomSizeCodeThrows) {
    auto rom = makeRom();
    rom[0x0148] = 0x09;  // no such size on DMG (Dot Matrix Game - GameBoy)
    EXPECT_THROW(Cartridge{rom}, std::runtime_error);
}

TEST(CartridgeTest, RamSizeFromCode) {
    auto rom = makeRom();
    rom[0x0149] = 0x00;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0x00u);  // No RAM

    rom[0x0149] = 0x02;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0x2000u);  // 8 KiB

    rom[0x0149] = 0x03;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0x8000u);  // 32 KiB

    rom[0x0149] = 0x04;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0x20000u);  // 128 KiB

    rom[0x0149] = 0x05;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0x10000u);  // 64 KiB
}

TEST(CartridgeTest, RamSizeCode0x01TreatedAsNoRam) {
    auto rom = makeRom();
    rom[0x0149] = 0x01;
    EXPECT_EQ(Cartridge(rom).header().ramSize, 0u);
}

TEST(CartridgeTest, UnknownRamSizeCodeThrows) {
    auto rom = makeRom();
    rom[0x0149] = 0x06;
    EXPECT_THROW(Cartridge{rom}, std::runtime_error);
}

TEST(CartridgeTest, ChecksumValidFromAllZeroHeader) {
    auto rom = makeRom();
    rom[0x014D] = 0xE7;  // 25 bytes of 0x00: 0 - 25 * 1 = -25 = 0xE7
    EXPECT_TRUE(Cartridge(rom).header().checksumValid);
}

TEST(CartridgeTest, ChecksumValidWithTitleByte) {
    auto rom = makeRom();
    rom[0x0134] = 'A';   // 0x41
    rom[0x014D] = 0xA6;  // -25 - 0x41 = -90 = 0xA6
    EXPECT_TRUE(Cartridge(rom).header().checksumValid);
}

TEST(CartridgeTest, ChecksumInvalidWhenMismatch) {
    auto rom = makeRom();
    rom[0x014D] = 0xE6;
    EXPECT_FALSE(Cartridge(rom).header().checksumValid);
}

TEST(CartridgeTest, ChecksumCoversLastByte0x014C) {
    auto rom = makeRom();
    rom[0x014C] = 0x01;
    rom[0x014D] = 0xE7;  // valid for all-zero header
    EXPECT_FALSE(Cartridge(rom).header().checksumValid);
}

TEST(CartridgeTest, ChecksumIgnoresBytesOutsideRange) {
    auto rom = makeRom();
    rom[0x0133] = 0x01;
    rom[0x014D] = 0xE7;  // valid for all-zero header
    rom[0x014E] = 0x01;
    EXPECT_TRUE(Cartridge(rom).header().checksumValid);
}

TEST(CartridgeTest, RomSmallerThanHeaderThrows) {
    EXPECT_THROW(Cartridge{makeRom(0x014F)}, std::runtime_error);  // header ends at 0x014F
    EXPECT_NO_THROW(Cartridge{makeRom(0x0150)});                   // smallest valid size
}

TEST(CartridgeTest, KeepsRomBytes) {
    auto rom = makeRom();
    rom[0x0150] = 0xC3;  // first byte of game code
    const Cartridge cart(rom);
    ASSERT_EQ(cart.rom().size(), 0x8000u);
    EXPECT_EQ(cart.rom()[0x0150], 0xC3);
}

TEST(CartridgeTest, FromFileLoadsRom) {
    auto rom = makeRom();
    writeTitle(rom, "FILETEST");
    const auto path = std::filesystem::temp_directory_path() / "gbemu_cartridge_test.gb";
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(rom.data()),
                  static_cast<std::streamsize>(rom.size()));
    }

    const Cartridge cart = Cartridge::fromFile(path.string());
    std::filesystem::remove(path);

    EXPECT_EQ(cart.header().title, "FILETEST");
    EXPECT_EQ(cart.rom().size(), rom.size());
}

TEST(CartridgeTest, FromFileMissingThrowsWithPath) {
    // Message must name file: an empty read would also throw "ROM too small"
    // so checking only expection type can't tell two errors part
    try {
        Cartridge::fromFile("/no/such/dir/missing.gb");
        FAIL() << "expected std::runtime_error";
    } catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("missing.gb"), std::string::npos);
    }
}

namespace {
// ROM of (32 KiB << romCode) bytes. Header: cartridge type, ROM size code, RAM size code
std::vector<std::uint8_t> makeBankedRom(std::uint8_t type, std::uint8_t romCode,
                                        std::uint8_t ramCode = 0x00) {
    auto rom = makeRom(static_cast<std::size_t>(0x8000) << romCode);
    rom[0x0147] = type;
    rom[0x0148] = romCode;
    rom[0x0149] = ramCode;
    for (std::size_t bank = 0; bank < rom.size() / 0x4000; ++bank) {
        rom[bank * 0x4000] =
            static_cast<std::uint8_t>(bank);  // marker: first byte of bank= bank number
    }
    return rom;
}
}  // namespace

TEST(CartridgeTest, UnsupportedCartridgeTypeThrows) {
    auto rom = makeRom();
    rom[0x0147] = 0x05;  // MBC2: not supported yet
    EXPECT_THROW(Cartridge{rom}, std::runtime_error);
}

TEST(CartridgeTest, RomOnlyReadsRomDirectly) {
    auto rom = makeRom();  // type 0x00 = ROM only
    rom[0x0100] = 0x3C;
    rom[0x7FFF] = 0x77;  // Last Rom byte
    Cartridge cart(rom);
    EXPECT_EQ(cart.read(0x0100), 0x3C);
    EXPECT_EQ(cart.read(0x7FFF), 0x77);
}

TEST(CartridgeTest, RomOnlyIgnoresBankWrites) {
    auto rom = makeRom();
    rom[0x4000] = 0x11;

    Cartridge cart(rom);
    cart.write(0x2000, 0x02);  // would select bank 2 on MBC1
    EXPECT_EQ(cart.read(0x4000), 0x11);
}

TEST(CartridgeTest, RomOnlyHasNoExternalRam) {
    Cartridge cart(makeRom());
    cart.write(0x0000, 0x0A);  // RAM enable does nothing without MBC
    cart.write(0xA000, 0x55);
    EXPECT_EQ(cart.read(0xA000), 0xFF);  // nothing there: open bus
}

TEST(CartridgeTest, Mbc1StartsWithBank1At0x4000) {
    Cartridge cart(makeBankedRom(0x01, 0x02));  // MBC1, 128 KiB = 8 banks
    EXPECT_EQ(cart.read(0x0000), 0);            // bank 0 fixed at 0x0000-0x3FFF
    EXPECT_EQ(cart.read(0x4000), 1);
}

TEST(CartridgeTest, Mbc1SelectsRomBank) {
    Cartridge cart(makeBankedRom(0x01, 0x02));  // 8 banks
    cart.write(0x2000, 0x05);
    EXPECT_EQ(cart.read(0x4000), 5);
    EXPECT_EQ(cart.read(0x0000), 0);

    cart.write(0x3FFF, 0x03);  // last address of register range
    EXPECT_EQ(cart.read(0x4000), 3);
}

TEST(CartridgeTest, Mbc1ReadsInsideSelectedBank) {
    auto rom = makeBankedRom(0x01, 0x02);
    rom[3 * 0x4000 + 0x0005] = 0xAB;  // bank 3, offset 5
    Cartridge cart(rom);
    cart.write(0x2000, 0x03);
    EXPECT_EQ(cart.read(0x4005), 0xAB);
}

TEST(CartridgeTest, Mbc1Bank0SelectsBank1) {
    Cartridge cart(makeBankedRom(0x01, 0x02));
    cart.write(0x2000, 0x03);
    cart.write(0x2000, 0x00);  // bank 0 is already at 0x0000: MBC1 maps bank 1 instead
    EXPECT_EQ(cart.read(0x4000), 1);
}

TEST(CartridgeTest, Mbc1RomBankUsesLow5Bits) {
    Cartridge cart(makeBankedRom(0x01, 0x05));  // 1 MiB = 64 banks
    cart.write(0x2000, 0xE2);                   // 1110 0010: low 5 bits = 2 counts
    EXPECT_EQ(cart.read(0x4000), 2);
}

TEST(CartridgeTest, Mbc1ZeroCheckUsesLow5Bits) {
    Cartridge cart(makeBankedRom(0x01, 0x05));  // 64 Banks
    cart.write(0x2000, 0x20);                   // 0010 0000: low 5 bits = 0 -> bank 1
    EXPECT_EQ(cart.read(0x4000), 1);
}

TEST(CartridgeTest, Mbc1RomBankMaskedToRomSize) {
    Cartridge cart(makeBankedRom(0x01, 0x02));  // 8 bank -> bankCount - 1 = 0111
    cart.write(0x2000, 0x0D);                   // 0000 1101: low 3 bits = 5
    EXPECT_EQ(cart.read(0x4000), 5);
}

TEST(CartridgeTest, Mbc1UpperBitsExtendRomBank) {
    Cartridge cart(makeBankedRom(0x01, 0x05));  // 64 banks
    cart.write(0x4000, 0x01);                   // bank bits 6-5 = 01
    cart.write(0x2000, 0x03);                   // bank bits 4-0 = 00011
    EXPECT_EQ(cart.read(0x4000), 0x23);         // 01 00011 = 35 = 0x23

    cart.write(0x2000, 0x00);            // low bit 0 -> 1, upper bits stay
    EXPECT_EQ(cart.read(0x4000), 0x21);  // 01 00001 = 33 = 0x21 (bank 0x20 is unreachable here,
                                         // romBank_ at 0x2000 never equal 0)
}

TEST(CartridgeTest, Mbc1Mode1RemapsBank0Area) {
    Cartridge cart(makeBankedRom(0x01, 0x05));  // 64 banks
    cart.write(0x5FFF, 0x01);                   // upper bits = 01 -> bank2_ = 1
    EXPECT_EQ(cart.read(0x0000), 0);            // mode 0: 0x0000-0x3FFF: is always bank 0

    cart.write(0x7FFF, 0x01);            // mode 1 (last address of range)
    EXPECT_EQ(cart.read(0x0000), 0x20);  // 01 00000 = bank 32 = 0x20
    cart.write(0x6000, 0x00);            // back to mode 0
    EXPECT_EQ(cart.read(0x0000), 0);
}

TEST(CartridgeTest, Mbc1RamDisabledByDefault) {
    Cartridge cart(makeBankedRom(0x02, 0x00, 0x02));  // MBC1 + RAM, 8 KiB RAM
    cart.write(0xA000, 0x55);                         // ignored: RAM not enabled
    EXPECT_EQ(cart.read(0xA000), 0xFF);

    cart.write(0x0000, 0x0A);            // enable
    EXPECT_EQ(cart.read(0xA000), 0x00);  // earlier write never landed
}

TEST(CartridgeTest, Mbc1RamEnableChecksLowNibbleOnly) {
    Cartridge cart(makeBankedRom(0x02, 0x00, 0x02));
    cart.write(0x1FFF, 0x5A);  // enable RAM
    cart.write(0xBFFF, 0x66);
    EXPECT_EQ(cart.read(0xBFFF), 0x66);

    cart.write(0x0000, 0x0B);  // RAM not enabled
    EXPECT_EQ(cart.read(0xBFFF), 0xFF);
}

TEST(CartridgeTest, Mbc1RamBankSelectedInMode1) {
    Cartridge cart(makeBankedRom(0x03, 0x00, 0x03));  // MBC1 + RAM + BATTERY, 32 KiB = 4 banks
    cart.write(0x0000, 0x0A);                         // RAM enable
    cart.write(0x6000, 0x01);                         // mode 1

    cart.write(0x4000, 0x02);
    cart.write(0xA000, 0x22);  // RAM bank 2
    cart.write(0x4000, 0x00);
    cart.write(0xA000, 0x11);  // RAM bank 0

    EXPECT_EQ(cart.read(0xA000), 0x11);
    cart.write(0x4000, 0x02);
    EXPECT_EQ(cart.read(0xA000), 0x22);
}

TEST(CartridgeTest, Mbc1RamBankIgnoredInMode0) {
    Cartridge cart(makeBankedRom(0x03, 0x00, 0x03));  // 4 RAM banks
    cart.write(0x0000, 0x0A);                         // enable RAM

    cart.write(0x4000, 0x02);  // bank2_ = 2, ignored for RAM in mode 0
    cart.write(0xA000, 0x22);  // still lands in RAM bank 0
    cart.write(0x4000, 0x00);
    EXPECT_EQ(cart.read(0xA000), 0x22);  // mode 0: always RAM bank 0
}
