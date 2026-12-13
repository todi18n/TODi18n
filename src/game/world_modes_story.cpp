// game::World - actors of the story sequences (game modes 10 / 11): the mode-11 title card (actor 0x60, Tod_e 0x004231E0),
// the parked car of mode 10 (actor 0x26, Tod_e 0x004846E0)

#include <cstring>

#include "game/mstack.h"
#include "game/world_modes.h"

namespace game {

namespace {

float F32(const ExeImage& exe, uint32_t va) {
    float f = 0;
    exe.Read(va, &f, 4);
    return f;
}

// Actor 0x60 in game mode 11 (0x004342E0 -> 0x00434DA0, same block): 200 frames of a 5 x 15 tile picture (Spr_DrawSimple
// depth 2); the tile set cycles with seedCounter % 10 (Tod_e table 0x004DBCFC, frames 60..72 of the table 0x004DBD08);
// at the end event flag 0xF8, texture 0x1FD released, flags &= ~0x20, Task_Kill
struct StoryTitle : WTask {
    int16_t timer = 0;  // +0x11C
    int16_t step = 0;   // +0x1312
};

void TaskStoryTitle(Task& tk) {
    World::Impl& w = *CurrentWorld();
    StoryTitle& t = tk.As<StoryTitle>();
    if (t.step == 0) {
        t.timer = 200;
        t.step = 1;
    }
    if (t.step == 1) {
        const uint32_t pick = static_cast<uint32_t>(static_cast<int32_t>(w.seedCounter) % 10) & ~1u;  // byte offset
        const uint32_t table = (t.timer < 0x49 && 0x3B < t.timer) ? 0x004DBD08 : 0x004DBCFC;
        const int base = w.exe.S16(table + pick);
        for (int row = 0, k = 0; row < 0x1E0; row += 0x20, k += 5)
            for (int col = 0, c = 0; col < 0x280; col += 0x80, ++c) {
                const size_t n = w.hudSprites.size();
                w.TodSprite(base + k + c, static_cast<float>(col), static_cast<float>(row), 2.0f, 0);
                if (w.hudSprites.size() > n) w.hudSprites.back().source = 0x004231E0;
            }
    }
    if (--t.timer < 1) {
        w.runner->flags[0xF8] = 1;  // 0x009C72F8
        // the picture's texture (0x1FD) released (resources are not modelled here)
        w.flags5900 &= ~0x20u;
        w.ts.KillCurrent();
    }
}

// Actor 0x26 state 0 (Tod_e 0x004846E0, story mode 10): the players' car parked at (-64.02, 0, 137.48),
// its lights and parts, and a sign facing the camera (models 0x1482.. / 0x1D71.. by the frame count, 0xB9E + count % 8);
// removed by event flag 0xE0
struct ParkedCar : WTask {
    float pos[3] = {};
    int rot[3] = {};
    int16_t step = 0;  // +0x1312
    int count = 0;     // +0x1320
};

float Bits(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}

void TaskParkedCar(Task& tk) {
    World::Impl& w = *CurrentWorld();
    ParkedCar& c = tk.As<ParkedCar>();
    if (w.runner->flags[0xE0] == 1) {
        w.ts.KillCurrent();
        return;
    }
    if (c.step == 0) {
        c.pos[0] = Bits(0xC2801838);
        c.pos[1] = 0.0f;
        c.pos[2] = Bits(0x43097B02);
        c.rot[0] = 0xCB0;
        c.rot[1] = 0x4E81;
        c.rot[2] = 0xD92;
        ++c.step;
    }
    Mat4 base = Mat4::Identity();
    mx::Translate(base, c.pos[0], c.pos[1], c.pos[2]);
    mx::RotY(base, c.rot[1]);
    w.Draw(0x1603, base);
    w.Draw(0x1608, base);
    Mat4 m = base;
    mx::Translate(m, 0.0f, Bits(0x412BD2F2), Bits(0x41366F00));
    mx::RotX(m, -0x1C00);
    mx::RotZ(m, 0x4000);
    mx::RotX(m, 0x1C00);
    w.Draw(0x8FD, m);
    m = base;
    mx::Translate(m, Bits(0xC1211F8A), Bits(0x40C5AC71), Bits(0x40DB35A8));
    w.Draw(0x1606, m, 0xC);  // 0x004A79F0(0xC)
    w.Draw(0x1607, m, 0xC);
    m = base;
    mx::Translate(m, Bits(0x41213B64), Bits(0x40C6C083), Bits(0x40DA9100));
    w.Draw(0x1604, m);
    w.Draw(0x1605, m);
    m = base;
    mx::Translate(m, 0.0f, Bits(0x4076617C), Bits(0x4181CA8C));
    w.Draw(0x1609, m);
    m = base;
    mx::Translate(m, 0.0f, Bits(0x4076617C), Bits(0xC14AC56D));
    w.Draw(0x160A, m);
    ++c.count;
    int pitch = 0, yaw = 0;
    mx::DirToAngles(w.cam.pos[0] - c.pos[0], 0.0f, w.cam.pos[2] - c.pos[2], &pitch, &yaw);  // 0x004016B0
    m = Mat4::Identity();
    mx::Translate(m, c.pos[0], c.pos[1] + F32(w.exe, 0x004DA6BC), c.pos[2]);
    mx::RotY(m, yaw);
    w.Draw(c.count < 0x28 ? c.count % 0x28 + 0x1482 : c.count % 0x28 + 0x1D71, m);
    mx::Translate(m, 0.0f, 0.0f, 5.0f);
    mx::Scale(m, 5.0f, 5.0f, 5.0f);
    w.Draw(c.count % 8 + 0xB9E, m);
}

// Actor 0x50 (Tod_e 0x004AA5E0, spawned by op 0x0C): the name cards of the story intro ("James", "Gary", ...; kinds 12..15,
// sprite bases 0x2D / 0x31 / 0x35 / 0x39) and the date caption ("2000 2 26" on the clouds; kind 16, base 0x29). The
// actor (position = the record's x / y, params[0] = kind) counts frames and creates sprite effects (0x004AAA80, the
// same task as the game-over letters' 0x00499C60) at 0 / 0x78 / 0x7D / 0x82 / 0x87 / 0x8C / 0x91 (kinds 12..15:
// 0x004AA6A0, kind 16: 0x004AA890); it ends after frame 0xA0.
struct NameCard : WTask {
    float x = 0, y = 0;
    int base = 0;
    bool date = false;  // kind 16 (0x004AA890)
    int count = 0;      // +8 of the actor's block 0x18
};

void TaskNameCard(Task& tk) {
    World::Impl& w = *CurrentWorld();
    NameCard& c = tk.As<NameCard>();
    const float a = F32(w.exe, 0x004DB124), b = F32(w.exe, 0x004DA5D4), d = F32(w.exe, 0x004DB310);
    const int id = c.base;
    const float x = c.x, y = c.y;
    if (c.date) {
        switch (c.count) {
        case 0x00: w.SpawnSpriteFx(id + 3, x, y, 1, 1, 0, 0x82, 0, 2); break;
        case 0x78: w.SpawnSpriteFx(id, x + a, y + a, 1, 1, 1, 0x14, 0, 0); break;
        case 0x7D: w.SpawnSpriteFx(id + 1, x - b, y + b, 1, 1, 1, 0x14, 0, 0); break;
        case 0x82: w.SpawnSpriteFx(id + 2, x, y - a, 1, 1, 1, 0x14, 0, 0); break;
        case 0x87: w.SpawnSpriteFx(id, x + b, y + a, 1, 1, 1, 0x14, 0, 0); break;
        case 0x8C: w.SpawnSpriteFx(id + 1, x - a, y - b, 1, 1, 1, 0x14, 0, 0); break;
        case 0x91: w.SpawnSpriteFx(id + 3, x, y, 1, 1, 1, 0x14, 1, 1); break;
        default: break;
        }
    } else {
        switch (c.count) {
        case 0x00: w.SpawnSpriteFx(id, x, y, 1, 1, 0, 0x82, 0, 2); break;
        case 0x78: w.SpawnSpriteFx(id + 1, x + a, y + a, 1, 1, 1, 0x14, 0, 0); break;
        case 0x7D: w.SpawnSpriteFx(id + 2, x - b, y + b, 2.0f, 1.5f, 1, 0x14, 0, 0); break;
        case 0x82: w.SpawnSpriteFx(id + 3, x, y - b, 1, 1, 1, 0x14, 0, 0); break;
        case 0x87: w.SpawnSpriteFx(id + 1, x - d, y - d, 1, 1, 1, 0x14, 0, 0); break;
        case 0x8C: w.SpawnSpriteFx(id + 3, x + d, y + d, 1, 1, 1, 0x14, 0, 0); break;
        case 0x91: w.SpawnSpriteFx(id, x, y, 1, 1, 1, 0x14, 1, 1); break;
        default: break;
        }
    }
    if (++c.count > 0xA0) w.ts.KillCurrent();  // Task_Kill 0x004BDCE0
}

}  // namespace

// The story-mode actors (false: another actor / mode)
bool SpawnStory(World::Impl& w, Task& t, SpawnTask& s) {
    const SpawnRecord& r = s.rec;
    if (r.type == 0x60 && w.gameMode == 11 && w.runner->cfg.gameType != 3) {
        w.flags5900 |= 0x20;  // 0x004342E0
        auto d = std::make_unique<StoryTitle>();
        d->fn = 0x004231E0;
        t.data = std::move(d);
        t.fn = TaskStoryTitle;
        TaskStoryTitle(t);
        return true;
    }
    if (r.type == 0x50) {  // 0x004AA5E0
        const uint32_t kind = static_cast<uint32_t>(r.ParamS32(0));
        if (kind < 0xC || kind > 0x10) return false;
        auto d = std::make_unique<NameCard>();
        d->fn = 0x004AA5E0;
        d->x = r.pos[0];
        d->y = r.pos[1];
        d->date = kind == 0x10;
        d->base = kind == 0x10 ? 0x29 : 0x2D + 4 * static_cast<int>(kind - 0xC);
        t.data = std::move(d);
        t.fn = TaskNameCard;
        return true;
    }
    if (r.type == 0x26 && r.state == 0) {  // 0x0048E290 -> 0x0048E350 (runs at once)
        auto d = std::make_unique<ParkedCar>();
        d->fn = 0x004846E0;
        t.data = std::move(d);
        t.fn = TaskParkedCar;
        TaskParkedCar(t);
        return true;
    }
    return false;
}

}  // namespace game
