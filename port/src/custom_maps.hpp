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

// A custom session has no campaign save or progression until per-map saves exist.
bool Active();
void SetActive(bool active);
} // namespace CustomMaps
