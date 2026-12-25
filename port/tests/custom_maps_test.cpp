#include "../src/custom_maps.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#if !defined(_WIN32)
// The standalone test uses paths as written.
const char* port_resolve_path(const char* path, char* out)
{
    std::snprintf(out, 4096, "%s", path);
    return out;
}
#endif

namespace fs = std::filesystem;

void Word(std::ofstream& file, unsigned value)
{
    for (int i = 0; i < 4; ++i)
        file.put(static_cast<char>(value >> (8 * i)));
}

void Bytes(std::ofstream& file, size_t count)
{
    std::vector<char> bytes(count);
    file.write(bytes.data(), bytes.size());
}

void MakeMap(const fs::path& dir, bool valid)
{
    fs::create_directories(dir);
    std::ofstream gmp(dir / "map.gmp", std::ios::binary);
    gmp.write("GBMP\xf4\x01", 6);
    gmp.write("DMAP", 4);
    Word(gmp, 262144 + 8 + 8 + 12);
    Bytes(gmp, 262144);
    Word(gmp, 2);
    Word(gmp, valid ? 1 : 255);
    Word(gmp, 0);
    Word(gmp, 1);
    Bytes(gmp, 12);
    gmp.write("RGEN", 4);
    Word(gmp, 0x2210 + 2 * 0x1108 + 6);
    Bytes(gmp, 0x2210 + 2 * 0x1108 + 6);
    std::ofstream sty(dir / "style.STY", std::ios::binary);
    sty.write("GBST\xbc\x02", 6);
    for (const char* tag : {"TILE", "PPAL", "PALX", "SPRG", "SPRX"})
    {
        sty.write(tag, 4);
        Word(sty, 4);
        Bytes(sty, 4);
    }
    std::ofstream scr(dir / "script.scr", std::ios::binary);
    Bytes(scr, 77538);
}

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed at line " << __LINE__ << "\n"; return 1; } } while (0)

int main()
{
    const fs::path old = fs::current_path();
    const fs::path temp = fs::temp_directory_path() / ("reg2-maps-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(temp);
    fs::current_path(temp);
    struct Cleanup
    {
        fs::path old, temp;
        ~Cleanup() { fs::current_path(old); fs::remove_all(temp); }
    } cleanup{old, temp};

    CHECK(CustomMaps::List().empty());
    MakeMap("data/CustomMaps/Good map", true);
    MakeMap("data/CustomMaps/Broken", false);
    fs::create_directories("data/CustomMaps/Empty");
    auto maps = CustomMaps::List();
    CHECK(maps.size() == 3);
    CHECK(maps[0].mName == "Broken" && !CustomMaps::Validate(maps[0]) && !maps[0].mError.empty());
    CHECK(maps[1].mName == "Empty" && !CustomMaps::Validate(maps[1]));
    CHECK(maps[2].mName == "Good map" && CustomMaps::Validate(maps[2]));
    std::ofstream("data/CustomMaps/Good map/other.gmp").put('x');
    CHECK(!CustomMaps::Validate(maps[2]));
    fs::remove("data/CustomMaps/Good map/other.gmp");
    CHECK(CustomMaps::Validate(maps[2]));
    const fs::path mapDir = "data/CustomMaps/Good map";
    const fs::path metadata = mapDir / "map.mmp";
    auto WriteMetadata = [&](const char* contents) {
        std::ofstream(metadata, std::ios::binary) << contents;
    };
    fs::rename(mapDir / "style.STY", "data/shared.sty");
    WriteMetadata("[Other]\r\nSTYFile = wrong.sty\r\n[MapFiles]\r\n styfile = shared.sty \r\n");
    CHECK(CustomMaps::Validate(maps[2]) && maps[2].mStyle == "data/shared.sty");
    WriteMetadata("[MapFiles]\nSTYFile = ../shared.sty\n");
    CHECK(!CustomMaps::Validate(maps[2]));
    WriteMetadata("[MapFiles]\nSTYFile = missing.sty\n");
    CHECK(!CustomMaps::Validate(maps[2]));
    WriteMetadata("[MapFiles]\nSTYFile = shared.sty\nSTYFile = shared.sty\n");
    CHECK(!CustomMaps::Validate(maps[2]));
    // A style supplied with the map takes precedence over metadata.
    fs::rename("data/shared.sty", mapDir / "style.STY");
    CHECK(CustomMaps::Validate(maps[2]) && maps[2].mStyle == "data/CustomMaps/Good map/style.STY");
    fs::remove(metadata);
    // A mission referenced by the main script must be present and complete.
    {
        std::ofstream scr("data/CustomMaps/Good map/script.scr", std::ios::binary);
        Bytes(scr, 77536);
        scr.put(17); scr.put(0);
        const char entry[] = {0, 0, 0, 0, 21, 0, 0, 0, 8, 'j', 'o', 'b', '.', 'm', 'i', 's', 0};
        scr.write(entry, sizeof(entry));
    }
    CHECK(!CustomMaps::Validate(maps[2]));
    fs::create_directories("data/CustomMaps/Good map/script");
    {
        std::ofstream mission("data/CustomMaps/Good map/script/job.SCR", std::ios::binary);
        Bytes(mission, 8 + 3072);
    }
    CHECK(CustomMaps::Validate(maps[2]));
    std::ofstream("data/CustomMaps/Good map/script/job.SCR", std::ios::binary).put('x');
    CHECK(!CustomMaps::Validate(maps[2]));
    char path[256];
    CHECK(CustomMaps::MissionPath("data/map/script.scr", "job.SCR", path, sizeof(path)));
    CHECK(std::string(path) == "data/map/script/job.SCR");
    CHECK(!CustomMaps::MissionPath("data/map/script.scr", "../job.SCR", path, sizeof(path)));
    CHECK(CustomMaps::SaveName("Good map", 3, path, sizeof(path)));
    CHECK(std::string(path) == "player/custom/Good map/plyslot3.svg");
    CHECK(!CustomMaps::SaveName("../Good map", 3, path, sizeof(path)));
    CHECK(!CustomMaps::SaveName("Good map", 8, path, sizeof(path)));
    CHECK(!CustomMaps::SaveName("Good map", 3, path, 4));
    fs::create_directories("player");
    CHECK(CustomMaps::EnsureSaveDirectory("Good map"));
    CHECK(!CustomMaps::SaveExists("Good map", 3));
    std::ofstream("player/custom/Good map/plyslot3.svg").put('x');
    std::ofstream("player/plyslot3.svg").put('y');
    CHECK(CustomMaps::SaveExists("Good map", 3));
    CHECK(!CustomMaps::SaveExists("Good map", 2));
    CHECK(!CustomMaps::SaveExists("Other map", 3));
    CHECK(CustomMaps::RemoveSave("Good map", 3));
    CHECK(fs::exists("player/plyslot3.svg"));
#if !defined(_WIN32)
    fs::create_directory_symlink("..", "player/custom/Redirect");
    CHECK(!CustomMaps::SaveName("Redirect", 3, path, sizeof(path)));
    CHECK(!CustomMaps::EnsureSaveDirectory("Redirect"));
#endif
    CustomMaps::Map traversal{"../Good map"};
    CHECK(!CustomMaps::Validate(traversal));
    fs::remove("data/CustomMaps/Good map/script.scr");
    CHECK(!CustomMaps::Validate(maps[2]));
    CHECK(!CustomMaps::Active());
    CustomMaps::SetActive(true);
    CHECK(CustomMaps::Active());
    CustomMaps::SetActive(false);
    return 0;
}
