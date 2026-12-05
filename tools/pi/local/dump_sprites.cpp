// Scratch tool: decode every sprite of the prepared TOD bank, save those with orange pixels (skip-hint candidates).
#include <cstdio>
#include <string>
#include <vector>
#include "game/typing_reference.h"
#include "game/texture.h"
#include "game/prs.h"
#include <cstring>
using namespace game;
int main(int argc, char** argv) {
    TypingReference ref; std::string err;
    if (!ref.Load(argv[1], &err, false)) { fprintf(stderr, "load: %s\n", err.c_str()); return 1; }
    printf("sprites %zu\n", ref.SourceSpriteCount());
    for (int id = 0; id < (int)ref.SourceSpriteCount(); ++id) {
        const auto* sp = ref.SourceSprite(0x4000 + id); if (!sp) continue;
        const auto* res = ref.Resource(sp->file, 1); if (!res) continue;
        for (size_t t = 0; t < res->textures.size(); ++t) {
            const auto& d = res->textures[t];
            if (d.id != (sp->texture & 0x7FFFFFFFu)) continue;
            std::vector<uint8_t> dec; { uint32_t want = 0; if (res->bytes.size() > 4) memcpy(&want, res->bytes.data(), 4);
                if (want > 0 && want < (64u<<20)) { dec.resize(want); if (DecompressPrsSafe(res->bytes.data()+4, res->bytes.size()-4, dec.data(), dec.size()) != (int)want) dec.clear(); } }
            if (dec.empty()) dec = res->bytes;
            std::vector<uint16_t> texels; uint16_t pal[16] = {};
            if (t < res->texturePalettes.size() && res->texturePalettes[t] < ref.Palettes().size()) for (int k = 0; k < 16; ++k) pal[k] = ConvertPaletteEntry(ref.Palettes()[res->texturePalettes[t]][k], PixelFormatOf(d));
            if (!DecodeTexels(dec.data(), dec.size(), d, pal, texels)) continue;
            std::vector<uint8_t> rgba(texels.size() * 4);
            if (!TexelsToRgba(texels.data(), texels.size(), PixelFormatOf(d), rgba.data())) continue;
            int orange = 0;
            for (size_t i = 0; i < texels.size(); ++i) { const uint8_t *p = &rgba[i*4]; if (p[3] > 100 && p[0] > 200 && p[1] > 110 && p[1] < 210 && p[2] < 120) ++orange; }
            if (d.width < 200 || d.width > 512 || d.height < 16 || d.height > 64) continue;
            char name[256]; snprintf(name, sizeof name, "%s/s%04x_%s_%dx%d_%d.ppm", argv[2], id, res->name.c_str(), d.width, d.height, orange);
            FILE* f = fopen(name, "wb"); fprintf(f, "P6\n%d %d\n255\n", d.width, d.height);
            for (size_t i = 0; i < texels.size(); ++i) { const uint8_t* p = &rgba[i*4]; uint8_t o[3] = {p[3]?p[0]:0, p[3]?p[1]:0, p[3]?p[2]:0}; fwrite(o, 1, 3, f); }
            fclose(f); printf("%s\n", name);
        }
    }
}
