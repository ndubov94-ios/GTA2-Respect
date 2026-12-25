#pragma once

#include <stddef.h>
#include <string>
#include <vector>

namespace CustomMaps
{
struct Map
{
    std::string mName;
    std::string mMap;
    std::string mStyle;
    std::string mScript;
    std::string mError;
};

// Refreshes the list from data/CustomMaps. Invalid folders remain visible.
std::vector<Map> List();
bool Validate(Map& map);

// Build the path of a mission stored under the main script's stem.
bool MissionPath(const char* script, const char* mission, char* out, size_t size);

// Paths are keyed by the validated map folder name and the player slot.
bool SaveName(const std::string& map, unsigned slot, char* out, size_t size);
bool EnsureSaveDirectory(const std::string& map);
bool RemoveSave(const std::string& map, unsigned slot);
bool SaveExists(const std::string& map, unsigned slot);

// A custom session has no campaign save or progression until per-map saves exist.
bool Active();
void SetActive(bool active);
void SetActiveMap(const std::string& name);
const std::string& ActiveName();
} // namespace CustomMaps
