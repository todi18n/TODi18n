// tod_tables_test <Tod_e.exe>: the table addresses of game/tod_tables.h (Phase 3 specs) point at the expected tables.
#include <cstdio>
#include <cstring>
#include <string>

#include "game/exe_image.h"
#include "game/tod_tables.h"

static int failures = 0;
#define EXPECT(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static std::string Name(const game::ExeImage& e, uint32_t table, int i) { return e.CStr(e.U32(table + 4u * i)); }

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: tod_tables_test <Tod_e.exe>\n"); return 2; }
    game::ExeImage e;
    if (!e.Load(argv[1])) { fprintf(stderr, "cannot load %s\n", argv[1]); return 2; }
    EXPECT(Name(e, game::tod::kPolNames, 1) == "common.bin");
    EXPECT(Name(e, game::tod::kMotNames, 1) == "ans.bin");
    EXPECT(Name(e, game::tod::kTexNames, 1) == "common.bin");
    EXPECT(e.InData(game::tod::kModelToPolfile));
    EXPECT(e.InData(game::tod::kSeTable));
    // the first 16-byte texture descriptor table of file 1 is mapped data
    EXPECT(e.InData(e.U32(game::tod::kTexDescPtrs + 4)));
    if (!failures) printf("tod_tables_test OK\n");
    return failures ? 1 : 0;
}
