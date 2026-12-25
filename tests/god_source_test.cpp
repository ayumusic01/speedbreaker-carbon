// Tests for reading Xbox 360 Games on Demand (SVOD) packages through
// install/OpenDiscSource: the LIVE header, Data#### block layout (hash blocks
// interleaved every 204 data blocks), and the XDVDFS tree inside. Builds a
// small synthetic package in a scratch folder; no game files are needed.
#include <install/disc_source.h>
#include <install/manifest.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; printf("  FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)

namespace
{
    namespace fs = std::filesystem;
    constexpr uint64_t kBlock = 0x1000;
    constexpr uint64_t kHashesPerBlock = kBlock / 20;
    constexpr uint64_t kGroupBlocks = kHashesPerBlock;
    constexpr uint32_t kDataBlocks = 207;   // crosses the first group boundary (204)
    constexpr uint32_t kGdfSectors = (kDataBlocks + 1) * 2;

    void Put32(std::vector<uint8_t>& buf, size_t at, uint32_t v)
    {
        buf[at] = uint8_t(v);
        buf[at + 1] = uint8_t(v >> 8);
        buf[at + 2] = uint8_t(v >> 16);
        buf[at + 3] = uint8_t(v >> 24);
    }

    void Put32Be(std::vector<uint8_t>& buf, size_t at, uint32_t v)
    {
        buf[at] = uint8_t(v >> 24);
        buf[at + 1] = uint8_t(v >> 16);
        buf[at + 2] = uint8_t(v >> 8);
        buf[at + 3] = uint8_t(v);
    }

    void Put64Be(std::vector<uint8_t>& buf, size_t at, uint64_t v)
    {
        Put32Be(buf, at, uint32_t(v >> 32));
        Put32Be(buf, at + 4, uint32_t(v));
    }

    // Byte offset in Data0000 of logical data block `b`.
    size_t BlockAt(uint32_t b)
    {
        return size_t((b + 2 + b / kHashesPerBlock) * kBlock);
    }

    // Writes `bytes` into the virtual GDF image at `imageOffset` (a multiple of
    // 0x1000), filling the remaining bytes of each block with a pattern so a
    // reader that skips the wrong number of hash blocks is caught.
    void PutImage(std::vector<uint8_t>& part, uint64_t imageOffset, const std::vector<uint8_t>& bytes)
    {
        uint64_t at = imageOffset;
        for (size_t i = 0; i < bytes.size();)
        {
            uint32_t block = uint32_t(at / kBlock);
            size_t inBlock = size_t(at % kBlock);
            size_t n = std::min(bytes.size() - i, size_t(kBlock - inBlock));
            size_t pos = BlockAt(block) + inBlock;
            for (size_t j = 0; j < n; j++)
                part[pos + j] = bytes[i + j];
            i += n;
            at += n;
        }
    }

    void FillPattern(std::vector<uint8_t>& part, uint32_t block, uint8_t value)
    {
        size_t pos = BlockAt(block);
        std::memset(part.data() + pos, value, size_t(kBlock));
    }

    void MakePackage(const fs::path& dir)
    {
        std::error_code ec;
        fs::create_directories(dir, ec);
        const std::string name = "D7216ACD838DD7E229C0";
        fs::path header = dir / name;
        fs::path dataDir = dir / (name + ".data");
        fs::create_directories(dataDir, ec);

        // One 0x1000 top hash block + one 0x1000 hash block per group +
        // kDataBlocks data blocks.
        uint32_t groups = (kDataBlocks + kGroupBlocks - 1) / uint32_t(kGroupBlocks);
        uint64_t partSize = (1 + groups + kDataBlocks) * kBlock;
        std::vector<uint8_t> part(size_t(partSize), 0);

        // GDF volume descriptor at image offset 32 * 0x800 = 0x10000 (block 16).
        std::vector<uint8_t> descriptor(0x800, 0);
        std::memcpy(descriptor.data(), "MICROSOFT*XBOX*MEDIA", 20);
        Put32(descriptor, 0x14, 0x24);      // root directory at sector 0x24 (block 18)
        Put32(descriptor, 0x18, 0x800);     // directory table size
        std::memcpy(descriptor.data() + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
        PutImage(part, 32 * 0x800, descriptor);

        // Directory entries (binary tree): "default.xex" at sector 0x194
        // (block 202), size 0x3000 so its read crosses the 204-block group.
        std::vector<uint8_t> root(0x800, 0xFF);
        auto entry = [&](size_t at, uint16_t left, uint16_t right, uint32_t sector, uint32_t size, const char* name)
        {
            root[at] = uint8_t(left); root[at + 1] = uint8_t(left >> 8);
            root[at + 2] = uint8_t(right); root[at + 3] = uint8_t(right >> 8);
            Put32(root, at + 4, sector);
            Put32(root, at + 8, size);
            root[at + 12] = 0x80;
            root[at + 13] = uint8_t(std::strlen(name));
            std::memcpy(root.data() + at + 14, name, std::strlen(name));
        };
        entry(0, 0, 0, 202 * 2, 0x3000, "default.xex");
        PutImage(part, 0x24 * 0x800, root);

        // Distinct bytes on each side of the group boundary (204).
        FillPattern(part, 202, 0xAA);
        FillPattern(part, 203, 0xBB);
        FillPattern(part, 204, 0xDD);
        std::vector<uint8_t> xexHead = { 'X', 'E', 'X', '2', 1, 2, 3, 4 };
        PutImage(part, 202 * kBlock, xexHead);

        {
            std::ofstream f(dataDir / "Data0000", std::ios::binary);
            f.write(reinterpret_cast<const char*>(part.data()), std::streamsize(part.size()));
        }

        std::vector<uint8_t> hdr(0xB000, 0);
        std::memcpy(hdr.data(), "LIVE", 4);
        Put32Be(hdr, 0x344, 0x7000);        // Games on Demand
        hdr[0x379] = 0x24;                  // SvodDeviceDescriptor length
        hdr[0x391] = 0x00;                  // features: iso2god IMAGE layout
        hdr[0x392] = uint8_t(kDataBlocks >> 16); // num data blocks (24-bit BE)
        hdr[0x393] = uint8_t(kDataBlocks >> 8);
        hdr[0x394] = uint8_t(kDataBlocks);
        hdr[0x395] = hdr[0x396] = hdr[0x397] = 0; // start data block
        Put32Be(hdr, 0x39D, 1);             // data file count
        Put64Be(hdr, 0x3A1, partSize);      // combined data size
        Put32Be(hdr, 0x3A9, 1);             // volume type: SVOD
        {
            std::ofstream f(header, std::ios::binary);
            f.write(reinterpret_cast<const char*>(hdr.data()), std::streamsize(hdr.size()));
        }
    }

    void CheckSource(const fs::path& path, const char* label)
    {
        std::unique_ptr<install::DiscSource> source;
        install::Result r = install::OpenDiscSource(path, source);
        CHECK(r.Ok(), "%s: open failed: %s", label, r.message.c_str());
        if (!r.Ok())
            return;
        CHECK(source->Kind() == install::SourceKind::God, "%s: not a GOD source", label);
        CHECK(source->Files().size() == 1, "%s: %zu files (expected 1)", label, source->Files().size());
        const install::DiscFile* xex = source->Find("default.xex");
        CHECK(xex != nullptr && xex->size == 0x3000, "%s: default.xex missing or wrong size", label);
        if (!xex)
            return;
        std::string error;
        auto reader = source->Open(*xex, error);
        CHECK(reader != nullptr, "%s: cannot open default.xex: %s", label, error.c_str());
        if (!reader)
            return;
        std::vector<uint8_t> buf(0x3000);
        CHECK(reader->Read(0, buf.data(), buf.size(), error), "%s: read failed: %s", label, error.c_str());
        CHECK(std::memcmp(buf.data(), "XEX2", 4) == 0, "%s: bad file head", label);
        CHECK(buf[0x1000] == 0xBB && buf[0x2000] == 0xDD, "%s: pattern across the 204-block group", label);
        // No hash block may leak into the file's bytes.
        for (size_t i = 8; i < buf.size(); i++)
            if (buf[i] != 0xAA && buf[i] != 0xBB && buf[i] != 0xDD)
            {
                CHECK(false, "%s: unexpected byte at %zu: %02X", label, i, buf[i]);
                break;
            }
    }
}

int main(int argc, char** argv)
{
    fs::path scratch = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "god_source_test";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    MakePackage(scratch);
    CheckSource(scratch / "D7216ACD838DD7E229C0", "header");
    CheckSource(scratch, "package folder");

    // A package whose last part is cut short is refused unless allowTruncated
    // is set; with it, the files that remain are still listed.
    const fs::path part = scratch / "D7216ACD838DD7E229C0.data" / "Data0000";
    uintmax_t fullSize = fs::file_size(part);
    {
        std::error_code truncEc;
        fs::resize_file(part, fullSize - 0x800, truncEc);
        CHECK(!truncEc, "truncate last part");
        std::unique_ptr<install::DiscSource> source;
        install::Result r = install::OpenDiscSource(scratch, source);
        CHECK(r.error == install::Error::TruncatedImage, "cut-short package refused: error %d", int(r.error));
        CHECK(!source, "cut-short package leaves no source");
        install::Result partial = install::OpenDiscSource(scratch, source, { .allowTruncated = true });
        CHECK(partial.error == install::Error::TruncatedImage && source && source->Truncated()
            && source->Find("default.xex"), "allowTruncated lists what is left");
    }
    {
        std::error_code truncEc;
        fs::resize_file(part, 0, truncEc);
        std::unique_ptr<install::DiscSource> source;
        install::Result r = install::OpenDiscSource(scratch, source, { .allowTruncated = true });
        CHECK(r.error == install::Error::TruncatedImage && !source, "no data parts: no source");
    }
    if (g_failures)
    {
        printf("%d failure(s)\n", g_failures);
        return 1;
    }
    printf("god_source_test: all checks passed\n");
    return 0;
}
