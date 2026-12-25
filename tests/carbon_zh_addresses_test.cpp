// SpeedBreaker runtime. GPL-3.0-or-later (see COPYING).
//
// carbon_zh_addresses_test <ppc-carbon-zh dir> <config/carbon_zh/carbon_zh.toml>
//                          <runtime/game/carbon/guest_addresses.h>
// The Chinese GOD edition's runtime hooks point at the right generated code
// and guest globals. A different XEX or config must fail here, not silently
// in a game. Build with -DSB_GAME_CARBON_ZH=1 (tests/CMakeLists.txt does).
#include <game/carbon/guest_addresses.h>
#include <game/carbon/split_screen.h>
#include <apu/ea_cpu_budget.h>
#include <kernel/xlanguage.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    int s_failed = 0;

    void Check(bool ok, const std::string& what)
    {
        if (!ok)
        {
            s_failed++;
            fprintf(stderr, "FAIL: %s\n", what.c_str());
        }
    }

    std::string Read(const std::filesystem::path& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    // Walk the generated C++ comments to find the guest addresses a function
    // actually reads or writes (lis rX,imm -> addi / load / store off(rX)).
    std::map<uint32_t, int> AddressesIn(const std::string& code, const std::string& function)
    {
        const std::string head = "PPC_FUNC_IMPL(__imp__" + function + ") {";
        const size_t at = code.find(head);
        if (at == std::string::npos)
            return {};
        const size_t end = code.find("\n}\n", at);
        const std::string body = code.substr(at, end == std::string::npos ? std::string::npos : end - at);
        const std::regex lis(R"(//\s*lis\s+(r\d+),\s*(-?\d+))");
        const std::regex addi(R"(//\s*addi\s+(r\d+),(r\d+),\s*(-?\d+))");
        const std::regex use(R"(//\s*(\w+)\s+(?:f\d+|r\d+),\s*(-?\d+)\((r\d+)\))");
        std::map<std::string, uint32_t> regs;
        std::map<uint32_t, int> count;
        std::istringstream in(body);
        std::string line;
        while (std::getline(in, line))
        {
            std::smatch m;
            if (std::regex_search(line, m, lis))
                regs[m[1]] = uint32_t(std::stoll(m[2])) << 16;
            else if (std::regex_search(line, m, addi) && regs.count(m[2]))
                regs[m[1]] = regs[m[2]] + uint32_t(std::stoll(m[3]));
            else if (std::regex_search(line, m, use) && regs.count(m[3]))
                count[regs[m[3]] + uint32_t(std::stoll(m[2]))]++;
        }
        return count;
    }

    void Mapping()
    {
        Check(CARBON_GUEST(0x820103C0u) == 0x820103C0u, "rodata (16/9 aspect) did not move");
        Check(CARBON_GUEST(0x8204EC64u) == 0x8204EC64u, "EA's float constant did not move");
        Check(CARBON_GUEST(0x82452DC4u) == 0x82452D7Cu, "the frame's quantiser call return address");
        Check(CARBON_GUEST(0x825AA7C8u) == 0x825AA798u, "the light trail's ring write return address");
        Check(CARBON_GUEST(0x8216DB60u) == 0x8216DB60u, "early code did not move");
        Check(CARBON_GUEST(0x824680C8u) == 0x82468080u, "the quantiser function start");
        Check(CARBON_GUEST(0x826CD9D8u) == 0x826CD8B8u, "the EA budget check");
        Check(CARBON_GUEST(0x827C9E58u) == 0x827C9D38u, "the movie pacing hook");
        Check(CARBON_GUEST(0x82C64320u) == 0x82C642A0u, "the split-screen flag");
        Check(CARBON_GUEST(0x82C64F88u) == 0x82C64F08u, "the frame's ticks");
        Check(CARBON_GUEST(0x82C65270u) == 0x82C651F0u, "the front-end matrix cache");
        Check(CARBON_GUEST(0x82C65418u) == 0x82C65398u, "the race mode");
        Check(CARBON_GUEST(0x82C721D0u) == 0x82C72150u, "the per-view table");
        Check(CARBON_GUEST(0x82C7ABCCu) == 0x82C7AB4Cu, "the frame's seconds");
        Check(CARBON_GUEST(0x82FF2B78u) == 0x82FF2AF8u, "the EA mixer");
        Check(CARBON_GUEST(0x82FF3520u) == 0x82FF34A0u, "the empty controller layout");
        Check(game::carbon_split::kSplitFlag == 0x82C642A0u, "split_screen.h uses the Chinese flag");
        Check(game::carbon_split::kRaceMode == 0x82C65398u, "split_screen.h uses the Chinese race mode");
        Check(apu::ea_budget::carbon::kMixer == 0x82FF2AF8u, "ea_cpu_budget.h uses the Chinese mixer");
        Check(apu::ea_budget::carbon::kBudgetCheck == 0x826CD8B8u, "ea_cpu_budget.h uses the Chinese budget check");
    }

    void GeneratedCode(const std::filesystem::path& ppc)
    {
        std::string all;
        for (const auto& entry : std::filesystem::directory_iterator(ppc))
        {
            const std::string file = entry.path().filename().string();
            if (file.rfind("ppc_recomp.", 0) == 0 && entry.path().extension() == ".cpp")
                all += Read(entry.path());
        }
        Check(all.find("PPC_FUNC_IMPL(__imp__sub_82468080) {") != std::string::npos,
            "the quantiser override symbol exists (sub_82468080)");
        Check(all.find("ctx.lr = 0x82452D7C;") != std::string::npos,
            "the frame calls the quantiser with lr 0x82452D7C");
        Check(all.find("ctx.lr = 0x825AA798;") != std::string::npos,
            "the ring write returns to 0x825AA798");
        Check(all.find("PPC_FUNC_IMPL(__imp__sub_826CDAB0) {") != std::string::npos,
            "the EA over-budget function symbol exists (sub_826CDAB0)");

        // The split-screen byte: Set(3015)'s store and Get(3015)'s load.
        const auto set = AddressesIn(all, "sub_821F24D0");
        Check(set.count(CARBON_GUEST(0x82C64320u)) > 0, "Set(3015) stores the Chinese split-screen flag");
        const auto get = AddressesIn(all, "sub_821F1F90");
        Check(get.count(CARBON_GUEST(0x82C64320u)) > 0, "Get(3015) reads the Chinese split-screen flag");

        // The quantiser: writes both the frame's ticks and its time in seconds.
        const auto quantiser = AddressesIn(all, "sub_82468080");
        Check(quantiser.count(CARBON_GUEST(0x82C64F88u)) > 0, "the quantiser writes the Chinese frame ticks");
        Check(quantiser.count(CARBON_GUEST(0x82C7ABCCu)) > 0, "the quantiser writes the Chinese frame seconds");

        // The front-end matrix cache and the EA mixer.
        const auto upload = AddressesIn(all, "sub_824F4E50");
        Check(upload.count(CARBON_GUEST(0x82C65270u)) > 0, "the upload keeps the Chinese matrix cache");
        const auto budget = AddressesIn(all, "sub_826CD848");
        Check(budget.count(CARBON_GUEST(0x82FF2B78u)) > 0, "EA's budget check times the Chinese mixer");
    }

    void Config(const std::filesystem::path& toml, const std::filesystem::path& header)
    {
        const std::string text = Read(toml);
        // The midasm hooks in the config must be the translated addresses.
        const std::pair<const char*, uint32_t> hooks[] = {
            { "GameFrameTime", 0x824532A4u },
            { "WorldStepCount", 0x82529C60u },
            { "WorldNoStep", 0x82529C2Cu },
            { "UltrawideProjection", 0x822CED84u },
            { "UltrawideFrontEnd", 0x8250AD60u },
        };
        for (const auto& [name, us] : hooks)
        {
            const std::string needle = std::string("name = \"") + name + "\"";
            const size_t at = text.find(needle);
            const size_t addr = at == std::string::npos ? std::string::npos : text.find("address = 0x", at);
            char want[32];
            snprintf(want, sizeof(want), "address = 0x%08X", CARBON_GUEST(us));
            Check(addr != std::string::npos && text.compare(addr, std::strlen(want), want) == 0,
                std::string(name) + " hook matches CARBON_GUEST");
        }
        Check(text.find("out_directory_path = \"../../ppc-carbon-zh\"") != std::string::npos,
            "the config writes ppc-carbon-zh");
        const std::string h = Read(header);
        Check(h.find("#define __imp__sub_824680C8 __imp__sub_82468080") != std::string::npos,
            "the quantiser symbol is aliased");
    }
}

int main(int argc, char** argv)
{
    Check(kernel::kXLanguage == 8, "the Chinese build reports XLanguage kTChinese (8)");
    if (argc != 4)
    {
        fprintf(stderr, "usage: carbon_zh_addresses_test <ppc-carbon-zh> <carbon_zh.toml> <guest_addresses.h>\n");
        return 2;
    }
    Mapping();
    GeneratedCode(argv[1]);
    Config(argv[2], argv[3]);
    if (s_failed)
    {
        fprintf(stderr, "%d check(s) failed\n", s_failed);
        return 1;
    }
    printf("carbon_zh_addresses_test: all checks passed\n");
    return 0;
}
