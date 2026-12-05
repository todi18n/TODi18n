// game::World - civilian attachments (script ops 0x13 / 0x14 / 0x15, per frame 0x0048CD10): items carried on a node
// (records of 31 words in exe data: {node, model, kind, rot x, rot y, rot z, function, 6 x {x, y, z, scale} by the
// civilian's attachment slot +0x82}); the record's function runs every frame and hands the item over when the script
// block's flags (+0x00) contain the entry's mask (life 0x0048DCC0, other items 0x0048DD60). See notes/agents/stage1b.md.

#include <cstring>

#include "game/mstack.h"
#include "game/world_internal.h"
#include "game/tod_civ_items.h"
#include "game/world_typing_original.h"

namespace game {

namespace {

// 0x00415630: a life below the maximum 0x009A2440 (5), else 300 points; true = life given
bool LifeUpItem(World::Impl& w, int p) {
    if (p < 0 || p > 1) return false;
    if (w.typingReferenceActive) {  // The Typing of the Dead: the life box is the "LIFE RECOVERY" item (5 lives at most, 150 base points when full)
        const int before = w.player[p].lives;
        const auto reward = TypingAddLife(before);
        w.player[p].lives = int16_t(reward.lives);
        if (reward.basePoints) w.TypingController(p).addBasePoints(reward.basePoints);
        return reward.basePoints == 0;
    }
    const int cap = w.runner->cfg.gameType == 1 ? ItemLivesMax(w, p) : 5;  // game type 1: items +5 (0x009A2245)
    if (w.player[p].lives >= cap) {
        w.AddScore(p, 300);  // 0x004156C0
        return false;
    }
    ++w.player[p].lives;
    return true;
}


// A dword of a civilian attachment record / item list. The Typing of the Dead's scripts name addresses of its own exe
// (tod_civ_items.h); the Hod2 image does not hold them. Its life-up / item functions 0x4827D0 / 0x482870 are Hod2's
// 0x0048DCC0 / 0x0048DD60, and the life box (0x50DCA0) uses the life icon model 23481 (the exe's 0x1100 is no TOD model).
uint32_t CivWordAt(World::Impl& w, uint32_t va) {
    if (w.typingReferenceActive)
        for (const auto& b : kTodCivBlocks)
            if (va >= b.va && va < b.va + 4 * b.words.size()) {
                uint32_t v = b.words.begin()[(va - b.va) / 4];
                if (b.va >= 0x0050DCA0u && b.va < 0x0050E3A0u && (va - b.va) < 0x80) {  // an attachment record
                    const uint32_t off = va - b.va;
                    if (off == 0x18) v = v == 0x004827D0u ? 0x0048DCC0u : v == 0x00482870u ? 0x0048DD60u : v;
                    if (off == 4 && b.va == 0x0050DCA0u) v = 23481;
                }
                return v;
            }
    return w.exe.U32(va);
}
float CivFloatAt(World::Impl& w, uint32_t va) {
    const uint32_t v = CivWordAt(w, va);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

// The extra model of an attachment kind (the switch of 0x0048CD10 / 0x0048CBF0 / 0x0048DD60), 0: none
int AttachExtraModel(int kind) {
    switch (kind) {
    case 3: return 0x10A5;
    case 4: return 0x10A7;
    case 5: return 0x10A9;
    case 6: return 0x10A3;
    case 7: return 0x107F;
    case 8: return 0x1081;
    case 9: return 0x1083;
    case 10: return 0x107D;
    case 0xE: return 0x1098;
    case 0xF: return 0x1099;
    case 0x10: return 0x108C;
    case 0x12: return 0x108B;
    default: return 0;
    }
}

}  // namespace

// ops 0x13 (record, mask) / 0x14 (mask: record chosen by 0x15) / 0x15 (weighted record list {weight, record}, -1 ends)
void World::Impl::CivAttachOp(CivTask& c, int op, uint32_t a1, uint32_t a2) {
    CivCtl& k = c.c;
    if (static const bool log = getenv("HOTD2_CIVLOG") != nullptr; log) fprintf(stderr, "CIV f=%d attach op 0x%X a1=%X a2=%X civ kind %d\n", int(frame), op, a1, a2, int(c.anim.kind));
    if (op == 0x13) {  // 0x0048CAE0
        k.attachList.push_back({ a1, a2 });
        ++k.attachCount;
    } else if (op == 0x14) {  // 0x0048CB60
        k.attachList.push_back({ k.attachChosen, a1 });
        ++k.attachCount;
    } else if (op == 0x15) {  // 0x0048CBF0
        int total = 0;
        for (uint32_t q = a1; static_cast<int32_t>(CivWordAt(*this, q)) != -1; q += 8) total += static_cast<int32_t>(CivWordAt(*this, q));
        const int r = total != 0 ? Rand(0x0048CC12) % total : 0;
        uint32_t q = a1 + 4;
        for (int v = r - static_cast<int32_t>(CivWordAt(*this, a1)); -1 < v; q += 8) v -= static_cast<int32_t>(CivWordAt(*this, q + 4));
        k.attachChosen = CivWordAt(*this, q);
        if (getenv("HOTD2_CIVLOG")) fprintf(stderr, "CIV f=%d item list %X chose record %X kind %d model %d\n", int(frame), a1, k.attachChosen, int(CivWordAt(*this, k.attachChosen + 8)), int(CivWordAt(*this, k.attachChosen + 4)));
        // 0x0041D5D0: load requests of the kind's extra model and the item's model
        if (residency) {
            if (const int extra = AttachExtraModel(static_cast<int32_t>(CivWordAt(*this, k.attachChosen + 8))))
                resQueue.push_back({ 0x50, static_cast<uint32_t>(extra) });
            resQueue.push_back({ 0x50, CivWordAt(*this, k.attachChosen + 4) });
        }
        // 0x0041D6D0: its texture file 0x0056B0F4[kind * 4]
        // (scr_item_*: texFiles; applied at once, the port's queue timing model is left as it was)
        const uint32_t kind = CivWordAt(*this, k.attachChosen + 8);
        if (kind < 33) ProcessRequest({ 0x54, static_cast<uint32_t>(exe.S16(0x0056B0F4 + kind * 4)) });
    }
}

// 0x0048CD10: draw the attachments on their nodes and run their functions; collected ones are removed
void World::Impl::CivAttachments(CivTask& c) {
    CivCtl& k = c.c;
    if (k.attachCount == 0) return;
    const int slot = k.attachSlot;
    bool removed = false;
    for (size_t i = 0; i < k.attachList.size(); ++i) {
        const uint32_t r = k.attachList[i].first;
        const auto U = [&](uint32_t off) { return CivWordAt(*this, r + off); };
        const auto F = [&](uint32_t off) { return CivFloatAt(*this, r + off); };
        const int node = static_cast<int32_t>(U(0));
        const int kind = static_cast<int32_t>(U(8));
        int model = static_cast<int32_t>(U(4));
        // Tod_e item records name Hod2's item models, whose textures TOD does not have: the hand holds the pickup card's icon model
        // (tod_item.bin) placed like the life box, which was checked against the original.
        const bool icon = typingReferenceActive && r >= 0x0050DD20u && r < 0x0050E3A0u && TypingOriginalIconModel(kind) > 0;
        if (icon) {
            model = TypingOriginalIconModel(kind);
            if (const int file = typingReference.ModelFile(model);  // loaded on demand, as the pickup card does
                file >= 0 && (model >= int(modelLoaded.size()) || !modelLoaded[model]))
                ProcessRequest({ 0x52, uint32_t(file) });
        }
        const uint32_t soff = 0x1C + static_cast<uint32_t>(slot) * 16;
        const float sc = icon ? 1.0f : F(soff + 12);
        Mat4 m = c.anim.nodes[node & 31].world;
        mx::RotX(m, icon ? 0x4000 : static_cast<int32_t>(U(0xC)));
        mx::RotZ(m, icon ? 0xC000 : static_cast<int32_t>(U(0x14)));
        mx::RotY(m, icon ? 0 : static_cast<int32_t>(U(0x10)));
        if (icon) mx::Translate(m, 0.0f, 1.0f, 1.0f);
        else mx::Translate(m, F(soff), F(soff + 4), F(soff + 8));
        if (sc != 1.0f) mx::Scale(m, sc, sc, sc);
        Draw(model, m);
        int extra = 0;
        float lift = 0;
        switch (kind) {
        case 3: Draw(0x10A5, m); break;
        case 4: Draw(0x10A7, m); break;
        case 5: Draw(0x10A9, m); break;
        case 6: Draw(0x10A3, m); break;
        case 7: extra = 0x107F; lift = 6.5f; break;
        case 8: extra = 0x1081; lift = 6.5f; break;
        case 9: extra = 0x1083; lift = 6.5f; break;
        case 10: extra = 0x107D; lift = 6.5f; break;
        case 0xE: extra = 0x1098; lift = 2.0f; break;
        case 0xF: extra = 0x1099; lift = 2.0f; break;
        case 0x10: extra = 0x108C; lift = 2.0f; break;
        case 0x12: extra = 0x108B; lift = 2.0f; break;
        default: break;
        }
        if (extra != 0) {  // camera-facing in view space (0x004A9E10 on the model-view stack)
            Mat4 q = m;
            mx::Translate(q, 0.0f, lift, 0.0f);
            float tw[3], tv[3];
            mx::GetTranslation(q, tw);
            mx::Transform(cam.view, tw, tv);
            const float f = sc * c.anim.scale;
            Mat4 v = Mat4::Identity();
            mx::Translate(v, tv[0], tv[1], tv[2]);
            mx::Scale(v, f, f, f);
            mx::Translate(v, 0.0f, -lift, 0.0f);
            Draw(extra, v, 8, -1.0f, false, -1, true);
        }
        const uint32_t fn = U(0x18);
        const uint32_t mask = k.attachList[i].second;
        if (fn == 0x0048DCC0 || fn == 0x0048DD60) {
            if (mask & k.flags) {
                k.flags = (~mask & k.flags) | 0x400000;
                if (players == 1) {
                    if (k.scorePlayer != playersInGame) k.scorePlayer = static_cast<int16_t>(playersInGame);
                } else if (k.scorePlayer == -1) {
                    k.scorePlayer = static_cast<int16_t>(Rand(fn == 0x0048DCC0 ? 0x0048DD1B : 0x0048DDBB) & 1);
                }
                if (fn == 0x0048DCC0) {
                    // The life box is the ordinary paper pick-up card (item 1, LIFE RECOVERY); TypingOriginalPickup also
                    // applies the life (or the base points when full). Without it the life is granted with no label.
                    if (!TypingOriginalPickup(*this, k.scorePlayer, 1)) LifeUpItem(*this, k.scorePlayer);
                } else {
                    if (residency) {  // 0x0041D610: the extra model and the item's model released
                        if (const int extra = AttachExtraModel(kind)) resQueue.push_back({ 0x51, static_cast<uint32_t>(extra) });
                        resQueue.push_back({ 0x51, static_cast<uint32_t>(model) });
                    }
                    CivItemGiven(*this, kind);  // 0x0048DD60 (world_modes_items.cpp)
                }
            }
        } else if (fn != 0x0041EBB0) {
            Note("civilian attachment function " + std::to_string(fn) + " (0x0048CD10) not ported");
        }
        if (k.flags & 0x400000) {
            removed = true;
            k.flags &= ~0x400000u;
            k.attachList[i].first = 0;
            --k.attachCount;
        }
    }
    if (removed) {
        std::vector<std::pair<uint32_t, uint32_t>> keep;
        for (const auto& e : k.attachList)
            if (e.first != 0) keep.push_back(e);
        k.attachList = std::move(keep);
    }
}

}  // namespace game
