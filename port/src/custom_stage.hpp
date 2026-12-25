#pragma once

// The opt-in first-stage override accepts only bare resource names in data/.
namespace CustomStage
{
// Applies the opt-in resource selection after checking the files in data/.
bool Apply(char* map, char* style, char* script);

inline char Lower(char c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

inline bool StemChar(char c)
{
    c = Lower(c);
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

inline bool Parse(const char* value, char names[3][68])
{
    const char* extensions[] = {"gmp", "sty", "scr"};
    if (!value)
    {
        return false;
    }
    for (int i = 0; i < 3; ++i)
    {
        int n = 0;
        while (StemChar(*value) && n < 63)
        {
            names[i][n++] = *value++;
        }
        if (!n || *value++ != '.')
        {
            return false;
        }
        names[i][n++] = '.';
        for (int j = 0; j < 3; ++j)
        {
            if (Lower(*value) != extensions[i][j])
            {
                return false;
            }
            names[i][n++] = *value++;
        }
        names[i][n] = 0;
        if (*value != (i == 2 ? 0 : ','))
        {
            return false;
        }
        if (i != 2)
        {
            ++value;
        }
    }
    return true;
}
} // namespace CustomStage
