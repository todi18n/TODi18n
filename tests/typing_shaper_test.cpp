// Shapes shipped words again at run time (the word twice with a space between, so the importer has no entry for the text) and compares
// the akshara split and the pictures with the importer's own glyphs. argv[1]: lang directory, argv[2]: optional PGM dump prefix.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "game/string_join.h"
#include "game/typing_language.h"
#include "port/text/typing_shaper.h"

using namespace game;

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

// Similarity of two glyph pictures laid over each other (0..1): shared ink over total ink, tolerant of a pixel's shift
double Overlap(const TypingGlyphAtlas& a, int ga, int gb) {
    const auto& ra = a.rects[size_t(ga)]; const auto& rb = a.rects[size_t(gb)];
    const int w = std::min(ra.w, rb.w), h = a.boxHeight;
    double both = 0, any = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double p = a.alpha[size_t(ra.y + y) * a.width + ra.x + x], q = a.alpha[size_t(rb.y + y) * a.width + rb.x + x];
            both += std::min(p, q); any += std::max(p, q);
        }
    return any > 0 ? both / any : 1.0;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    TypingLanguageSetShaper(port::ShapeTypingText);
    double worst = 1;
    for (const char* code : {"hi", "mr", "bn", "te", "ta", "jv", "ko"}) {
        CHECK(TypingLanguageSet(code, dir));
        const TypingGlyphAtlas* atlas = TypingLanguageAtlas();
        CHECK(atlas);
        int words = 0, glyphs = 0;
        double sum = 0, low = 1;
        for (const auto& rec : TypingLanguageBank("Z000L010")) {
            const std::string text(rec.text);
            const auto shipped = TypingLanguageAksharas(text);
            if (shipped.empty()) continue;
            const std::vector<TypingAkshara> keep(shipped.begin(), shipped.end());
            const std::string novel = Join({text, " ", text});
            const auto fresh = TypingLanguageAksharas(novel);
            CHECK(fresh.size() == 2 * keep.size());
            for (size_t i = 0; i < keep.size(); ++i) {
                CHECK(fresh[i].start == keep[i].start);
                CHECK(fresh[i + keep.size()].start == keep[i].start + int(text.size()) + 1);
                const double o = Overlap(*atlas, keep[i].glyph, fresh[i].glyph);
                sum += o; ++glyphs; low = std::min(low, o);
                if (argc > 2 && words == 3 && i == 0) {
                    const std::string name = std::string(argv[2]) + code + ".pgm";
                    if (FILE* f = std::fopen(name.c_str(), "wb")) {
                        std::fprintf(f, "P5\n%d %d\n255\n", atlas->width, atlas->height);
                        std::fwrite(atlas->alpha.data(), 1, atlas->alpha.size(), f);
                        std::fclose(f);
                    }
                }
            }
            if (++words >= 60) break;
        }
        CHECK(words > 0);
        std::printf("%s: %d words, %d glyphs, mean overlap %.3f, lowest %.3f\n", code, words, glyphs, sum / glyphs, low);
        worst = std::min(worst, sum / glyphs);
    }
    CHECK(worst > 0.6);
    // Joined scripts: the forms computed for a word the importer never saw are the importer's own.
    for (const char* code : {"ar", "arz", "apc", "fa", "ur", "pa"}) {
        CHECK(TypingLanguageSet(code, dir));
        int words = 0;
        for (const char* name : {"Z000L010", "Z000L020", "Z000L030"}) {
            for (const auto& rec : TypingLanguageBank(name)) {
                const std::string text(rec.text);
                const auto shipped = TypingLanguageForms(text);
                if (shipped.empty()) continue;
                const std::vector<int> keep(shipped.begin(), shipped.end());
                const auto fresh = TypingLanguageForms(Join({text, " ", text}));
                CHECK(fresh.size() == 2 * keep.size() + 1);
                for (size_t i = 0; i < keep.size(); ++i) { CHECK(fresh[i] == keep[i]); CHECK(fresh[i + keep.size() + 1] == keep[i]); }
                CHECK(fresh[keep.size()] == -1);
                ++words;
            }
        }
        CHECK(words > 0);
        std::printf("%s: %d words joined like the importer\n", code, words);
    }
    return 0;
}
