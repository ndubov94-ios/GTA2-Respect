#include "custom_maps.hpp"
#include <algorithm>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <limits.h>
extern const char* port_resolve_path(const char* path, char* out);
#endif

namespace CustomMaps
{
namespace
{
bool sActive = false;
std::string sActiveName;
const char* const kRoot = "data/CustomMaps";

struct Entry
{
    std::string mName;
    bool mDirectory;
};

// Resolve the game's case-insensitive paths on case-sensitive hosts.
std::string HostPath(const std::string& path)
{
#if defined(_WIN32)
    return path;
#else
    char resolved[PATH_MAX];
    return port_resolve_path(path.c_str(), resolved);
#endif
}

std::vector<Entry> Entries(const std::string& path)
{
    std::vector<Entry> entries;
    const std::string host = HostPath(path);
#if defined(_WIN32)
    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA((host + "/*").c_str(), &data);
    if (handle != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                entries.push_back({data.cFileName, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
        } while (FindNextFileA(handle, &data));
        FindClose(handle);
    }
#else
    DIR* dir = opendir(host.c_str());
    if (dir)
    {
        while (dirent* entry = readdir(dir))
        {
            const std::string name = entry->d_name;
            struct stat info;
            if (lstat((host + "/" + name).c_str(), &info) == 0 && (S_ISDIR(info.st_mode) || S_ISREG(info.st_mode)))
                entries.push_back({name, S_ISDIR(info.st_mode)});
        }
        closedir(dir);
    }
#endif
    return entries;
}

bool SafeName(const std::string& name)
{
    if (name.empty() || name == "." || name == "..")
        return false;
    for (unsigned char c : name)
        if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"')
            return false;
    return true;
}

// Existing save directories must not redirect writes into campaign files.
bool SaveDirectoryOk(const std::string& path)
{
    const std::string host = HostPath(path);
#if defined(_WIN32)
    const DWORD attributes = GetFileAttributesA(host.c_str());
    return attributes == INVALID_FILE_ATTRIBUTES ||
        ((attributes & FILE_ATTRIBUTE_DIRECTORY) && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT));
#else
    struct stat info;
    if (lstat(host.c_str(), &info) != 0)
        return errno == ENOENT;
    return S_ISDIR(info.st_mode);
#endif
}

std::string Extension(const std::string& name)
{
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos)
        return "";
    std::string ext = name.substr(dot);
    for (char& c : ext)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return ext;
}

std::string Trim(const std::string& value)
{
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return "";
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::string Lower(std::string value)
{
    for (char& c : value)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return value;
}

// Multiplayer map metadata can name a style already installed in data/.
// Only accept a bare filename so metadata cannot redirect outside that folder.
bool SharedStyle(const std::string& metadata, std::string& style)
{
    FILE* file = fopen(HostPath(metadata).c_str(), "rb");
    if (!file)
        return false;
    bool section = false, found = false, valid = true;
    char line[1024];
    size_t total = 0;
    while (fgets(line, sizeof(line), file))
    {
        const size_t length = strlen(line);
        total += length;
        if (total > 65536 || (length == sizeof(line) - 1 && line[length - 1] != '\n'))
        {
            valid = false;
            break;
        }
        std::string text = Trim(line);
        if (text.empty() || text[0] == ';' || text[0] == '#')
            continue;
        if (text[0] == '[')
        {
            section = Lower(text) == "[mapfiles]";
            continue;
        }
        const size_t equals = text.find('=');
        if (!section || equals == std::string::npos || Lower(Trim(text.substr(0, equals))) != "styfile")
            continue;
        const std::string name = Trim(text.substr(equals + 1));
        if (found || !SafeName(name) || Extension(name) != ".sty")
        {
            valid = false;
            break;
        }
        found = true;
        style = "data/" + name;
        if (style.size() >= 256)
        {
            valid = false;
            break;
        }
    }
    valid = valid && !ferror(file);
    fclose(file);
    return valid && found;
}

uint32_t Read32(const unsigned char* p)
{
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// Check chunk boundaries and the sizes used by the engine before handing it the map.
bool CheckGmp(FILE* file, long size)
{
    if (size < 6 || size > 64 * 1024 * 1024)
        return false;
    unsigned char header[8];
    if (fread(header, 1, 6, file) != 6 || memcmp(header, "GBMP", 4) || header[4] != 0xf4 || header[5] != 1)
        return false;
    bool dmap = false, rgen = false;
    long pos = 6;
    unsigned chunks = 0;
    while (pos < size)
    {
        if (++chunks > 4096 || size - pos < 8 || fread(header, 1, 8, file) != 8)
            return false;
        uint32_t len = Read32(header + 4);
        pos += 8;
        if (len > static_cast<unsigned long>(size - pos))
            return false;
        if (!memcmp(header, "DMAP", 4))
        {
            const uint32_t base = 256 * 256 * 4;
            if (dmap || len < base + 8)
                return false;
            std::vector<uint32_t> bases(256 * 256);
            unsigned char word[4];
            for (uint32_t& index : bases)
            {
                if (fread(word, 1, 4, file) != 4)
                    return false;
                index = Read32(word);
            }
            if (fread(word, 1, 4, file) != 4)
                return false;
            uint32_t columns = Read32(word);
            if (!columns || columns > 0x20000 - 1024 || uint64_t(base) + 8 + uint64_t(columns) * 4 > len)
                return false;
            std::vector<uint32_t> data(columns);
            for (uint32_t& value : data)
            {
                if (fread(word, 1, 4, file) != 4)
                    return false;
                value = Read32(word);
            }
            if (fread(word, 1, 4, file) != 4)
                return false;
            uint32_t blocks = Read32(word);
            if (!blocks || blocks > 0x20000 - 200 || uint64_t(base) + 8 + uint64_t(columns) * 4 + uint64_t(blocks) * 12 != len)
                return false;
            for (uint32_t index : bases)
            {
                if (index >= columns)
                    return false;
                const uint32_t height = data[index] & 255;
                const uint32_t offset = (data[index] >> 8) & 255;
                if (height < offset || index + 1 + height - offset > columns)
                    return false;
                for (uint32_t j = index + 1; j < index + 1 + height - offset; ++j)
                    if (data[j] >= blocks)
                        return false;
            }
            dmap = true;
        }
        else if (!memcmp(header, "RGEN", 4))
        {
            if (rgen || len != 0x2210 + 2 * 0x1108 + 6)
                return false;
            rgen = true;
        }
        else if ((!memcmp(header, "MOBJ", 4) && len % 6) || (!memcmp(header, "LGHT", 4) && len % 16))
            return false;
        pos += len;
        if (fseek(file, pos, SEEK_SET))
            return false;
    }
    return dmap && rgen;
}

// Style chunks are read directly by the engine. Check their boundaries and essential data.
bool CheckStyle(FILE* file, long size)
{
    unsigned char header[8];
    if (size < 6 || size > 64 * 1024 * 1024 || fread(header, 1, 6, file) != 6 ||
        memcmp(header, "GBST", 4) || header[4] != 0xbc || header[5] != 2)
        return false;
    const char* required[] = {"TILE", "PPAL", "PALX", "SPRG", "SPRX"};
    unsigned mask = 0, chunks = 0;
    long pos = 6;
    while (pos < size)
    {
        if (++chunks > 4096 || size - pos < 8 || fread(header, 1, 8, file) != 8)
            return false;
        const uint32_t len = Read32(header + 4);
        pos += 8;
        if (len > static_cast<unsigned long>(size - pos))
            return false;
        for (unsigned i = 0; i < 5; ++i)
        {
            if (!memcmp(header, required[i], 4))
            {
                if (!len || (mask & (1u << i)))
                    return false;
                mask |= 1u << i;
            }
        }
        pos += len;
        if (fseek(file, pos, SEEK_SET))
            return false;
    }
    return mask == 31;
}

// The main script's string table names the mission scripts that the engine preloads.
bool CheckScript(FILE* file, long size, const std::string& path)
{
    const long table = 12000 + 65536;
    if (size < table + 2 || size > 82656 || fseek(file, table, SEEK_SET))
        return false;
    unsigned char length[2];
    if (fread(length, 1, 2, file) != 2)
        return false;
    const unsigned bytes = length[0] | unsigned(length[1]) << 8;
    if (bytes > 5118 || table + 2 + bytes > size)
        return false;
    unsigned pos = 0, count = 0, missions = 0;
    while (pos < bytes)
    {
        unsigned char entry[9];
        if (++count > 999 || bytes - pos < sizeof(entry) || fread(entry, 1, sizeof(entry), file) != sizeof(entry))
            return false;
        const unsigned n = entry[8];
        if (!n || n > bytes - pos - sizeof(entry))
            return false;
        std::vector<char> name(n);
        if (fread(name.data(), 1, n, file) != n)
            return false;
        if (!memchr(name.data(), 0, n))
            return false;
        if (entry[4] == 21 && entry[5] == 0)
        {
            if (++missions > 31)
                return false;
            const size_t len = strlen(name.data());
            if (len < 4)
                return false;
            std::string mission(name.data(), len - 3);
            mission += "SCR";
            if (!SafeName(mission))
                return false;
            char full[256];
            if (!MissionPath(path.c_str(), mission.c_str(), full, sizeof(full)))
                return false;
            FILE* sub = fopen(HostPath(full).c_str(), "rb");
            if (!sub)
                return false;
            bool valid = fseek(sub, 0, SEEK_END) == 0;
            long subSize = valid ? ftell(sub) : -1;
            unsigned char header[8];
            valid = valid && subSize >= 8 + 3072 && subSize <= 8 + 3072 + 20000 &&
                fseek(sub, 0, SEEK_SET) == 0 && fread(header, 1, 8, sub) == 8 && (header[0] | unsigned(header[1]) << 8) <= 4464 &&
                Read32(header + 4) <= 20000 && Read32(header + 4) == static_cast<unsigned long>(subSize - 8 - 3072);
            fclose(sub);
            if (!valid)
                return false;
        }
        pos += sizeof(entry) + n;
    }
    return true;
}

bool CheckFile(const std::string& path, int kind)
{
    FILE* file = fopen(HostPath(path).c_str(), "rb");
    if (!file)
        return false;
    bool valid = fseek(file, 0, SEEK_END) == 0;
    long size = valid ? ftell(file) : -1;
    valid = valid && size >= 0 && fseek(file, 0, SEEK_SET) == 0;
    if (valid && kind == 0)
        valid = CheckGmp(file, size);
    else if (valid && kind == 1)
        valid = CheckStyle(file, size);
    else if (valid)
        valid = CheckScript(file, size, path);
    fclose(file);
    return valid;
}
} // namespace

std::vector<Map> List()
{
    // The game data directory already exists. Create the user maps folder on first use.
    const std::string root = HostPath(kRoot);
#if defined(_WIN32)
    _mkdir(root.c_str());
#else
    mkdir(root.c_str(), 0755);
#endif
    std::vector<Map> maps;
    for (const Entry& entry : Entries(kRoot))
        if (entry.mDirectory && entry.mName != "." && entry.mName != "..")
            maps.push_back({entry.mName, "", "", "", ""});
    std::sort(maps.begin(), maps.end(), [](const Map& a, const Map& b) { return a.mName < b.mName; });
    return maps;
}

bool Validate(Map& map)
{
    map.mError.clear();
    map.mMap.clear();
    map.mStyle.clear();
    map.mScript.clear();
    if (!SafeName(map.mName))
    {
        map.mError = "Unsupported folder name";
        return false;
    }
    const std::string dir = std::string(kRoot) + "/" + map.mName;
    std::string* paths[] = {&map.mMap, &map.mStyle, &map.mScript};
    const char* exts[] = {".gmp", ".sty", ".scr"};
    std::string metadata;
    bool multipleMetadata = false;
    for (const Entry& entry : Entries(dir))
    {
        if (entry.mDirectory)
            continue;
        if (Extension(entry.mName) == ".mmp")
        {
            if (!metadata.empty())
                multipleMetadata = true;
            metadata = dir + "/" + entry.mName;
        }
        for (int i = 0; i < 3; ++i)
        {
            if (Extension(entry.mName) != exts[i])
                continue;
            const std::string path = dir + "/" + entry.mName;
            if (!SafeName(entry.mName) || path.size() >= 256)
            {
                map.mError = "Unsupported resource path";
                return false;
            }
            if (!paths[i]->empty())
            {
                map.mError = "Multiple resources of the same type";
                return false;
            }
            *paths[i] = path;
        }
    }
    if (map.mStyle.empty() && !metadata.empty())
    {
        if (multipleMetadata || metadata.size() >= 256 || !SharedStyle(metadata, map.mStyle))
        {
            map.mError = "Invalid or ambiguous MMP style reference";
            return false;
        }
    }
    for (int i = 0; i < 3; ++i)
    {
        if (paths[i]->empty())
        {
            map.mError = "Missing GMP, STY or SCR resource";
            return false;
        }
        if (!CheckFile(*paths[i], i))
        {
            map.mError = "Invalid " + std::string(exts[i]);
            return false;
        }
    }
    return true;
}

bool MissionPath(const char* script, const char* mission, char* out, size_t size)
{
    const char* dot = strrchr(script, '.');
    if (!dot || !SafeName(mission))
        return false;
    const size_t stem = static_cast<size_t>(dot - script);
    const int written = snprintf(out, size, "%.*s/%s", static_cast<int>(stem), script, mission);
    return written >= 0 && static_cast<size_t>(written) < size;
}

bool SaveName(const std::string& map, unsigned slot, char* out, size_t size)
{
    if (!SafeName(map) || slot >= 8 || map.size() >= 230)
        return false;
    if (!SaveDirectoryOk("player/custom") || !SaveDirectoryOk("player/custom/" + map))
        return false;
    const int written = snprintf(out, size, "player/custom/%s/plyslot%u.svg", map.c_str(), slot);
    return written >= 0 && static_cast<size_t>(written) < size;
}

bool EnsureSaveDirectory(const std::string& map)
{
    char name[256];
    if (!SaveName(map, 0, name, sizeof(name)))
        return false;
    const std::string root = HostPath("player/custom");
#if defined(_WIN32)
    _mkdir(root.c_str());
#else
    mkdir(root.c_str(), 0755);
#endif
    const std::string dir = HostPath("player/custom/" + map);
#if defined(_WIN32)
    _mkdir(dir.c_str());
#else
    mkdir(dir.c_str(), 0755);
#endif
    struct stat info;
    return stat(dir.c_str(), &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR;
}

bool RemoveSave(const std::string& map, unsigned slot)
{
    char name[256];
    if (!SaveName(map, slot, name, sizeof(name)))
        return false;
    return remove(HostPath(name).c_str()) == 0;
}

bool SaveExists(const std::string& map, unsigned slot)
{
    char name[256];
    if (!SaveName(map, slot, name, sizeof(name)))
        return false;
    FILE* file = fopen(HostPath(name).c_str(), "rb");
    if (!file)
        return false;
    fclose(file);
    return true;
}

bool Active() { return sActive; }
void SetActive(bool active)
{
    sActive = active;
    if (!active)
        sActiveName.clear();
}
void SetActiveMap(const std::string& name)
{
    sActiveName = name;
    sActive = true;
}
const std::string& ActiveName() { return sActiveName; }
} // namespace CustomMaps
