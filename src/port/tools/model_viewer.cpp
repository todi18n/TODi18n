// model_viewer <game dir> --kind K --motion M [--tick T] [--node N=ID]... [--hide N]... [--no-skin] [--mesh-hide ID:MASK]...
//              [--screenshot out.png] [--yaw Y] [--pitch P] [--size N] [--list]
// model_viewer <game dir> --model ID [--screenshot ...]            (one model by global id, as the game loads it)
//   --only ID:i,j,k   keep only those meshes of model ID (mesh numbers as --list prints them)
//   --also ID[@x,y,z]  add another model (optionally shifted by x,y,z) to a --model scene, e.g. an effect over a stage prop
//
// Composes a character exactly as the enemy draw does (World::Impl::AnimDraw): the skeleton's node models posed by
// game::EvaluatePose, node models replaceable (--node 1=0x1CFB, what EnemyInitPose does for the costume torso), plus the
// skinned attachments of tod::kSkinDefTable[kind] deformed by game::SkinDeform. --list prints every model with its meshes.
// Interactive keys: Left/Right rotate, Up/Down tilt, Home/End zoom, PageUp/PageDown step the tick, Space plays the motion, Esc quits.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "game/anim.h"
#include "game/skin.h"
#include "game/tod_tables.h"
#include "platform/platform.h"
#include "render/asset_store.h"
#include "render/model_renderer.h"

namespace {

struct Options {
    platform::CommonOptions common;
    std::string gameDir, screenshot;
    int kind = -1, motion = -1, tick = 0, model = -1;
    std::map<int, int> nodeModel;
    std::vector<int> hide;
    std::map<int, uint32_t> meshHide;
    std::map<int, std::vector<int>> only;  // --only ID:i,j,k
    struct Also { int id; float off[3]; };
    std::vector<Also> also;                // --also ID[@x,y,z]
    bool noSkin = false, list = false;
    std::string texPol, texOut;
    int texRef = -1;
    float yaw = 35, pitch = 15;
    int size = 768;
};

struct Part {
    game::Model model;
    std::string pol;
    int node = 0;
    int id = 0;
    float off[3] = {0, 0, 0};  // added to the node transform's translation (--also)
};

struct Viewer {
    port::AssetStore assets;
    port::ModelRenderer renderer;
    port::Camera cam;
    Options opt;
    game::Skeleton skel;
    game::Motion motion;
    std::vector<Part> parts;
    std::map<int, uint32_t> skinDefs;
    std::vector<std::unique_ptr<game::Model>> skinned;
    std::vector<std::unique_ptr<game::Model>> hidden;
    int tick = 0;
    bool playing = false;

    static game::Mat4 ToMat(const float* m) { game::Mat4 r; memcpy(r.m, m, 64); return r; }

    void Show() {
        skinned.clear();
        hidden.clear();
        const auto mats = game::EvaluatePose(skel, motion, tick);
        std::vector<port::ModelRenderer::SceneItem> items;
        auto add = [&](const game::Model* m, const std::string& pol, const game::Mat4& w) {
            port::ModelRenderer::SceneItem it;
            it.model = m;
            it.polName = pol;
            memcpy(it.transform, w.m, sizeof(it.transform));
            items.push_back(it);
        };
        auto addAt = [&](const game::Model* m, const Part& p, const game::Mat4& w) {
            game::Mat4 t = w;
            for (int q = 0; q < 3; ++q) t.m[12 + q] += p.off[q];
            add(m, p.pol, t);
        };
        for (const Part& p : parts) {
            const game::Model* m = &p.model;
            auto mh = opt.meshHide.find(p.id);
            auto on = opt.only.find(p.id);
            if (mh != opt.meshHide.end() || on != opt.only.end()) {
                hidden.push_back(std::make_unique<game::Model>(p.model));
                if (mh != opt.meshHide.end())
                    for (size_t i = 0; i < hidden.back()->meshes.size() && i < 32; ++i)
                        if (mh->second & (1u << i)) hidden.back()->meshes[i].strips.clear();
                if (on != opt.only.end())
                    for (size_t i = 0; i < hidden.back()->meshes.size(); ++i)
                        if (std::find(on->second.begin(), on->second.end(), static_cast<int>(i)) == on->second.end())
                            hidden.back()->meshes[i].strips.clear();
                m = hidden.back().get();
            }
            addAt(m, p, mats[p.node]);
        }
        if (!opt.noSkin) AddAttachments(mats, add);
        renderer.SetScene(assets, items);
    }

    template <class F> void AddAttachments(const std::vector<game::Mat4>& mats, F add) {
        const game::ExeImage& exe = assets.Exe();
        const uint32_t at = exe.U32(game::tod::kSkinDefTable + 4 * opt.kind);
        if (!exe.InData(at)) return;
        const int count = static_cast<int>(exe.U32(at));
        const uint32_t defs = exe.U32(at + 4);
        uint32_t tab = 0x005143D0;
        int skinNodes = 4;
        switch (opt.kind) {
        case 0xE: tab = 0x00514538; break;
        case 0x1F: case 0x46: case 0x4E: tab = 0x005146A0; skinNodes = 2; break;
        case 0x41: tab = 0x00514970; skinNodes = 2; break;
        case 0x4C: tab = 0x00514808; break;
        case 0x53: tab = 0x00514AD8; skinNodes = 2; break;
        default: break;
        }
        for (int i = 0; i < count && i < 32; ++i) {
            const uint32_t def = exe.U32(defs + 4 * i);
            if (!def) continue;
            const int id = static_cast<int>(exe.U32(def));
            const int baseNode = static_cast<int>(exe.U32(tab + i * 0x14 + 0x10)) & 15;
            Part p;
            if (!assets.ModelById(id, p.model, &p.pol)) { fprintf(stderr, "attachment %d: model %#x not found\n", i, id); continue; }
            game::Mat4 nodes[4];
            for (int k = 0; k < skinNodes; ++k)
                nodes[k] = mats[static_cast<int>(exe.U32(tab + i * 0x14 + (skinNodes == 2 ? 8 * k : 4 * k))) & 15];
            auto sd = skinDefs.find(id);
            skinned.push_back(std::make_unique<game::Model>(p.model));
            if (sd != skinDefs.end()) {
                game::SkinDef def2;
                if (game::LoadSkinDef(exe, sd->second, def2))
                    game::SkinDeform(def2, skinned.back()->blockStart, mats[baseNode], nodes, skinNodes, *skinned.back());
                if (opt.list) {
                    float mn[3] = {1e9f,1e9f,1e9f}, mx[3] = {-1e9f,-1e9f,-1e9f};
                    for (const auto& me : skinned.back()->meshes) for (const auto& st : me.strips) for (const auto& vv : st.vertices) for (int q = 0; q < 3; ++q) { mn[q] = std::min(mn[q], vv.pos[q]); mx[q] = std::max(mx[q], vv.pos[q]); }
                    printf("deformed %#x bounds x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]\n", id, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
                    for (int q = 0; q < skinNodes; ++q) printf("  skin node %d t %.2f %.2f %.2f\n", q, nodes[q].m[12], nodes[q].m[13], nodes[q].m[14]);
                    printf("  base t %.2f %.2f %.2f\n", mats[baseNode].m[12], mats[baseNode].m[13], mats[baseNode].m[14]);
                }
            }
            add(skinned.back().get(), p.pol, mats[baseNode]);
        }
    }
};

bool ParseArgs(int argc, char** argv, Options& o) {
    if (argc < 3) return false;
    o.gameDir = argv[1];
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto num = [&](const char* s) { return static_cast<int>(strtol(s, nullptr, 0)); };
        if (platform::ParseCommonArg(argc, argv, i, &o.common)) continue;
        if (a == "--screenshot" && i + 1 < argc) o.screenshot = argv[++i];
        else if (a == "--yaw" && i + 1 < argc) o.yaw = static_cast<float>(atof(argv[++i]));
        else if (a == "--pitch" && i + 1 < argc) o.pitch = static_cast<float>(atof(argv[++i]));
        else if (a == "--size" && i + 1 < argc) o.size = atoi(argv[++i]);
        else if (a == "--kind" && i + 1 < argc) o.kind = num(argv[++i]);
        else if (a == "--motion" && i + 1 < argc) o.motion = num(argv[++i]);
        else if (a == "--tick" && i + 1 < argc) o.tick = num(argv[++i]);
        else if (a == "--model" && i + 1 < argc) o.model = num(argv[++i]);
        else if (a == "--hide" && i + 1 < argc) o.hide.push_back(num(argv[++i]));
        else if (a == "--tex" && i + 3 < argc) { o.texPol = argv[++i]; o.texRef = num(argv[++i]); o.texOut = argv[++i]; }
        else if (a == "--no-skin") o.noSkin = true;
        else if (a == "--list") o.list = true;
        else if (a == "--node" && i + 1 < argc) {
            const std::string s = argv[++i];
            const size_t eq = s.find('=');
            if (eq == std::string::npos) return false;
            o.nodeModel[num(s.substr(0, eq).c_str())] = num(s.substr(eq + 1).c_str());
        } else if (a == "--mesh-hide" && i + 1 < argc) {
            const std::string s = argv[++i];
            const size_t c = s.find(':');
            if (c == std::string::npos) return false;
            o.meshHide[num(s.substr(0, c).c_str())] = static_cast<uint32_t>(strtoul(s.c_str() + c + 1, nullptr, 0));
        } else if (a == "--only" && i + 1 < argc) {
            const std::string s = argv[++i];
            const size_t c = s.find(':');
            if (c == std::string::npos) return false;
            std::vector<int>& keep = o.only[num(s.substr(0, c).c_str())];
            for (const char* q = s.c_str() + c + 1; *q;) {
                char* e = nullptr;
                keep.push_back(static_cast<int>(strtol(q, &e, 0)));
                if (e == q) return false;
                q = *e == ',' ? e + 1 : e;
            }
        } else if (a == "--also" && i + 1 < argc) {
            const std::string s = argv[++i];
            Options::Also al{num(s.c_str()), {0, 0, 0}};
            const size_t at = s.find('@');
            if (at != std::string::npos && sscanf(s.c_str() + at + 1, "%f,%f,%f", &al.off[0], &al.off[1], &al.off[2]) != 3) return false;
            o.also.push_back(al);
        } else return false;
    }
    return o.model >= 0 || o.texRef >= 0 || (o.kind >= 0 && o.motion >= 0);
}

void ListModel(int id, const game::Model& m, const std::string& pol) {
    printf("model %#x (%s): %zu meshes, sphere %.2f %.2f %.2f r %.2f\n", id, pol.c_str(), m.meshes.size(), m.sphere[0], m.sphere[1], m.sphere[2], m.sphere[3]);
    int k = 0;
    for (const auto& me : m.meshes) {
        float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
        size_t nv = 0;
        for (const auto& s : me.strips)
            for (const auto& v : s.vertices) {
                ++nv;
                for (int a = 0; a < 3; ++a) { mn[a] = std::min(mn[a], v.pos[a]); mx[a] = std::max(mx[a], v.pos[a]); }
            }
        float far = 0;
        for (const auto& st : me.strips)
            for (const auto& v : st.vertices) {
                const float dx = v.pos[0] - me.material.Sphere(0), dy = v.pos[1] - me.material.Sphere(1), dz = v.pos[2] - me.material.Sphere(2);
                far = std::max(far, std::sqrt(dx * dx + dy * dy + dz * dz));
            }
        printf("  [farthest vertex %.2f] ", far);
        printf("  mesh %2d tex %08x isp %08x tsp %08x strips %zu verts %zu x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f] sphere %.2f %.2f %.2f r %.2f\n", k++,
               me.material.TextureRef(), me.material.Isp(), me.material.Tsp(), me.strips.size(), nv, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2],
               me.material.Sphere(0), me.material.Sphere(1), me.material.Sphere(2), me.material.Sphere(3));
    }
}

}  // namespace

int main(int argc, char** argv) {
    static Viewer v;
    if (!ParseArgs(argc, argv, v.opt)) {
        fprintf(stderr, "usage: model_viewer <game dir> --kind K --motion M [--tick T] [--node N=ID] [--hide N] [--no-skin] [--mesh-hide ID:MASK] [--list]\n"
                        "       model_viewer <game dir> --model ID [--only ID:i,j,k]... [--also ID[@x,y,z]]...\n"
                        "options: --screenshot out.png --yaw Y --pitch P --size N %s\n", platform::CommonUsage());
        return 2;
    }
    Options& opt = v.opt;
    std::string err;
    if (!v.assets.Open(opt.gameDir, &err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    if (opt.texRef >= 0) {  // --tex POL REF OUT.png: the texture as the renderer gets it; alpha shown as a red/green split image (left rgb, right alpha)
        const port::RgbaImage* img = v.assets.Texture(opt.texPol, static_cast<uint32_t>(opt.texRef));
        if (!img) { fprintf(stderr, "texture %d of %s not found\n", opt.texRef, opt.texPol.c_str()); return 1; }
        std::vector<uint8_t> px(static_cast<size_t>(img->width) * 2 * img->height * 4);
        int minA = 255, maxA = 0; size_t zeroA = 0;
        for (int y = 0; y < img->height; ++y)
            for (int x = 0; x < img->width; ++x) {
                const uint8_t* src = &img->pixels[(static_cast<size_t>(y) * img->width + x) * 4];
                uint8_t* l = &px[(static_cast<size_t>(y) * img->width * 2 + x) * 4];
                uint8_t* r = &px[(static_cast<size_t>(y) * img->width * 2 + img->width + x) * 4];
                l[0] = src[0]; l[1] = src[1]; l[2] = src[2]; l[3] = 255;
                r[0] = r[1] = r[2] = src[3]; r[3] = 255;
                minA = std::min<int>(minA, src[3]); maxA = std::max<int>(maxA, src[3]); zeroA += src[3] < 128;
            }
        printf("%s ref %d: %dx%d alpha min %d max %d, %zu texels below 128\n", opt.texPol.c_str(), opt.texRef, img->width, img->height, minA, maxA, zeroA);
        platform::Platform plat2;
        platform::Options po2; po2.window = false; std::string e2;
        plat2.Init(po2, &e2);
        return platform::Platform::SavePng(opt.texOut, px, img->width * 2, img->height) ? 0 : 1;
    }
    std::vector<port::ModelRenderer::SceneItem> single;
    if (opt.model >= 0) {
        Part p;
        p.id = opt.model;
        if (!v.assets.ModelById(opt.model, p.model, &p.pol)) { fprintf(stderr, "model %#x not found\n", opt.model); return 1; }
        if (opt.list) ListModel(p.id, p.model, p.pol);
        v.skel.nodes.resize(1);
        v.parts.push_back(std::move(p));
        for (const Options::Also& al : opt.also) {
            Part e;
            e.id = al.id;
            memcpy(e.off, al.off, sizeof(e.off));
            if (!v.assets.ModelById(al.id, e.model, &e.pol)) { fprintf(stderr, "model %#x not found\n", al.id); return 1; }
            if (opt.list) ListModel(e.id, e.model, e.pol);
            v.parts.push_back(std::move(e));
        }
        v.motion.ticks = 2;
        opt.noSkin = true;
    } else {
        const game::ExeImage& exe = v.assets.Exe();
        if (!game::LoadSkeleton(exe, opt.kind, v.skel)) { fprintf(stderr, "cannot load skeleton %d\n", opt.kind); return 1; }
        for (const auto& f : game::ListMotionFiles(exe)) {
            for (const auto& m : game::SplitMotionFile(exe, f, v.assets.File("mot/" + f.name), v.skel.nodeCount))
                if (m.id == opt.motion) v.motion = m;
            if (v.motion.id == opt.motion) break;
        }
        if (v.motion.id != opt.motion) { fprintf(stderr, "motion %d not found\n", opt.motion); return 1; }
        for (size_t i = 0; i < v.skel.nodes.size(); ++i) {
            const int idx = v.skel.nodes[i].index;
            int id = v.skel.nodes[i].modelId;
            auto sw = opt.nodeModel.find(idx);
            if (sw != opt.nodeModel.end()) id = sw->second;
            bool hide = false;
            for (int h : opt.hide) hide |= h == idx;
            printf("node %2d (slot %zu): model %#x%s%s\n", idx, i, v.skel.nodes[i].modelId, sw != opt.nodeModel.end() ? " -> swapped" : "", hide ? " hidden" : "");
            if (!id || hide) continue;
            Part p;
            p.id = id;
            p.node = static_cast<int>(i);
            if (!v.assets.ModelById(id, p.model, &p.pol)) { fprintf(stderr, "node %d: model %#x not found\n", idx, id); continue; }
            if (opt.list) ListModel(id, p.model, p.pol);
            v.parts.push_back(std::move(p));
        }
        v.skinDefs = game::SkinDefsByModel(exe);
        v.tick = opt.tick & ~1;
        if (opt.list) {
            const uint32_t at = exe.U32(game::tod::kSkinDefTable + 4 * opt.kind);
            if (exe.InData(at)) {
                const uint32_t defs = exe.U32(at + 4);
                for (int i = 0; i < static_cast<int>(exe.U32(at)); ++i) {
                    Part p;
                    const uint32_t def = exe.U32(defs + 4 * i);
                    if (def && v.assets.ModelById(static_cast<int>(exe.U32(def)), p.model, &p.pol)) ListModel(static_cast<int>(exe.U32(def)), p.model, p.pol);
                }
            }
        }
    }
    v.cam.yawDeg = opt.yaw;
    v.cam.pitchDeg = opt.pitch;

    const float clear[4] = { 0.18f, 0.2f, 0.26f, 1 };
    const bool headless = !opt.screenshot.empty();
    platform::Platform plat;
    platform::Options po;
    po.title = "model viewer";
    po.width = po.height = opt.size;
    po.window = !headless;
    po.gles = opt.common.renderer == platform::Renderer::Gles2;
    if (!plat.Init(po, &err)) { fprintf(stderr, "platform: %s\n", err.c_str()); return 1; }
    std::unique_ptr<port::GpuDevice> gpu = plat.CreateGpu(opt.common.renderer, opt.size, opt.size, !headless, 1, &err);
    if (!gpu || !v.renderer.Init(gpu.get(), &err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
    v.Show();

    if (headless) {
        gpu->BeginFrame(clear);
        v.renderer.Draw(opt.size, opt.size, v.cam);
        std::vector<uint8_t> pixels;
        if (!gpu->ReadPixels(&pixels) || !platform::Platform::SavePng(opt.screenshot, pixels, gpu->TargetWidth(), gpu->TargetHeight())) {
            fprintf(stderr, "failed to write %s\n", opt.screenshot.c_str());
            return 1;
        }
        return 0;
    }
    bool quit = false;
    while (!quit) {
        for (platform::Event ev; plat.PollEvent(&ev);) {
            using T = platform::Event::Type;
            using K = platform::Key;
            switch (ev.type) {
            case T::Quit: quit = true; break;
            case T::KeyDown:
                if (ev.key == K::Escape) quit = true;
                if (ev.key == K::Left) v.cam.yawDeg -= 5;
                if (ev.key == K::Right) v.cam.yawDeg += 5;
                if (ev.key == K::Up) v.cam.pitchDeg -= 5;
                if (ev.key == K::Down) v.cam.pitchDeg += 5;
                if (ev.key == K::Home) v.cam.distanceScale *= 0.9f;
                if (ev.key == K::End) v.cam.distanceScale *= 1.1f;
                if (opt.model < 0 && (ev.key == K::PageUp || ev.key == K::PageDown)) {
                    const int len = v.motion.ticks;
                    v.tick = ((v.tick + (ev.key == K::PageDown ? 2 : -2)) % len + len) % len & ~1;
                    v.Show();
                }
                if (ev.key == K::Space) v.playing = !v.playing;
                break;
            default: break;
            }
        }
        if (quit) break;
        if (opt.model < 0 && v.playing) { v.tick = (v.tick + 2) % v.motion.ticks & ~1; v.Show(); }
        gpu->BeginFrame(clear);
        v.renderer.Draw(gpu->TargetWidth(), gpu->TargetHeight(), v.cam);
        gpu->EndFrame();
    }
    return 0;
}
