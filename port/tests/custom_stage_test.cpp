#include "../src/custom_stage.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstring>
#include <initializer_list>

int main()
{
    char names[3][68];
    assert(CustomStage::Parse("my-map.gmp,bil.sty,mission.scr", names));
    assert(std::strcmp(names[0], "my-map.gmp") == 0);
    assert(CustomStage::Parse("MAP.GMP,STYLE.STY,SCRIPT.SCR", names));
    for (const char* value : {"", "../map.gmp,bil.sty,a.scr", "a.gmp,b.sty",
                              "a.gmp,b.sty,c.scr,extra", "a.gmp,b.scr,c.scr",
                              "a b.gmp,b.sty,c.scr"})
    {
        assert(!CustomStage::Parse(value, names));
    }
    assert(!CustomStage::Parse(nullptr, names));
}
