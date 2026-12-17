// Port-native typing simulation. Target handles are task serials plus damage-window
// tokens. Completions resolve live actors and validate native damage windows.
#include "game/config_editor.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string_view>

#include "game/key_layout.h"
#include "game/world_tod_menu.h"
#include "game/mstack.h"
#include "game/world_held.h"
#include "game/world_internal.h"
#include "game/typing_boss_rules.h"
#include "game/typing_report.h"
#include "game/typing_results.h"
#include "game/sound_table.h"
#include "game/world_typing_original.h"

namespace game {

bool TypingPrivateBat(World::Impl&, ActorTask&, TypingTargetSpec&, bool complete);
bool TypingDrillProp(World::Impl&, ActorTask&, TypingTargetSpec&, bool complete);
void TypingWordHud(World::Impl&);
void TypingWordMistakeHud(World::Impl&, uint32_t serial);
void TypingWordCompleteHud(World::Impl&, const TypingCompletion&,std::string_view text);
void TypingWordCancelAudio(World::Impl&, bool hadSelection);
void TypingKeyAudio(World::Impl&, bool mistake);
void TypingBoss5Mistype(World::Impl&, uint32_t serial, int player);

void TypingDeliver(ActorTask& a, int node) {
    const auto* world = CurrentWorld();
    if (world && world->cfg.portTyping && world->cfg.eventMode == 7 && world->cfg.gameType == 2) {
        // PC4B2180/4B22AF/4B2339: the completed word removes the
        // non-damaging key-hit marker. Flag2 retains its last key's node.
        if ((a.typingFlags & 2u) && a.hitNode[a.typingPlayer] > 0) node = a.hitNode[a.typingPlayer];
        a.flags34 &= ~0x1000u;
    }
    const uint32_t bit = 1u << (a.typingPlayer + 1);
    a.flags34 |= bit | 8u;
    a.hitNode[a.typingPlayer] = static_cast<int8_t>(node);
    if (EnemyNode* n = a.Node(node)) n->flags |= bit | 8u;
    a.typingStrike = true;
    ++a.typingRevision;
}

float TypingDamage(ActorTask& a, float base) {
    if (!a.typingStrike) return base;
    a.typingStrike = false;
    // A phrase is three ordinary hits, still consumed by the boss's own phase,
    // interrupt, score and death logic; it cannot directly change boss states.
    return base * 3.0f;
}

namespace {

using Adapter = bool (*)(World::Impl&, ActorTask&, TypingTargetSpec&, bool);
constexpr Adapter kBossAdapters[] = {TypingPrivateBat, TypingDrillProp, TypingNativeProp, TypingBoss1, TypingBoss2, TypingBoss3,
                                    TypingBoss4, TypingBoss5, TypingBoss6};

bool Ready(const World::Impl& w) {
    if(TypingDrillGameActive(w)&&!TypingDrillGameRunning(w))return false;
    return w.cfg.portTyping && w.gameMode == 6 && !w.paused && !w.typingResultsActive &&
           !w.typingChallenge.inputBlocked && w.canShoot != 0 &&
           !w.stageResults.shown && w.player[w.typingPlayer].state == 5;
}

bool Visible(World::Impl& w, const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
           v[2] < -0.1f && w.OnScreen(v);
}

// TOTD 0x004B26F0: optional prop words use the authored 640x480 rectangle
// and event-opcode 0x66's gate, independently of gun-target registration.
bool PropVisible(World::Impl& w, const float v[3]) {
    if (!w.typingPropsEnabled || !std::isfinite(v[0]) || !std::isfinite(v[1]) ||
        !std::isfinite(v[2]) || v[2] >= -0.1f) return false;
    const float x = w.focal * v[0] / v[2];
    const float y = w.focal * v[1] / v[2];
    return x >= -320.0f && x <= 320.0f && y >= -240.0f && y <= 240.0f;
}

// PC4B2520: distribute accepted letters across the original body/limb
// pairs. The node's100 bit records which member has already been used.
int DrillLetterNode(World::Impl& w, ActorTask& actor) {
    if (actor.typingFlags & 0x40000u) return 1;
    auto* enemy = dynamic_cast<EnemyTask*>(&actor);
    if (actor.typingFlags & 0x80000u) return enemy && enemy->c131F == 2 ? 17 : 24;
    if (actor.typingFlags & 0x100000u) return 2;
    if (!(actor.typingFlags & 0x10000000u) || !enemy) return 1;
    const double dx = double(enemy->pos[0]) - w.playerPos[0];
    const double dz = double(enemy->pos[2]) - w.playerPos[2];
    const int choices = std::sqrt(dx * dx + dz * dz) > 28.0 && enemy->behaviour != 4 ? 5 : 3;
    static constexpr int pairs[][2] = {{2,1},{3,4},{6,7},{10,11},{13,14}};
    const auto& pair = pairs[w.Rand(0x004B257B) % choices];
    int node = pair[1];
    if (const auto* part = actor.Node(node); part && (part->flags & 0x100u)) node = pair[0];
    if (enemy->anim.kind == 10 && node == 1) node = 2;
    if (auto* part = actor.Node(node)) part->flags |= 0x100u;
    return node;
}

void DrillLetterHit(World::Impl& w, bool mistake) {
    if (mistake || !w.cfg.portTyping) return;
    // Drill: only while the drill game runs. Arcade/Boss: the original logs the same limb hit reactions (motions 0x3F9/0x3FA
    // from the hit-reaction table) for accepted letters of ordinary zombie words (audit 2026-12-06).
    if (w.cfg.eventMode == 7 && w.cfg.gameType == 2 && !TypingDrillGameRunning(w)) return;
    const uint32_t serial = w.typing.selectedSerial();
    for (Task* task : w.ts.Live()) {
        if (!task->alive || task->serial != serial || !task->data) continue;
        auto* actor = dynamic_cast<ActorTask*>(task->data.get());
        if (!actor || !(actor->typingFlags & 3u)) return;
        // PC4B20DA..2172 /4B21CE..2264: every accepted key produces
        // native hit effects/reactions without HP damage or a new word.
        const int node = DrillLetterNode(w, *actor);
        actor->typingPlayer = w.typingPlayer;
        actor->hitNode[w.typingPlayer] = static_cast<int8_t>(node);
        actor->flags34 |= (1u << (w.typingPlayer + 1)) | 0x1008u;
        if (actor->typingFlags & 0x20000000u)
            if (auto* part = actor->Node(node)) part->flags |= 8u;
        return;
    }
}

uint32_t Token(const World::Impl& w, const ActorTask& a, const TypingTargetSpec& s) {
    return (s.token * 65599u) ^ (a.typingRevision * 0x9E3779B9u) ^ (w.typingEpoch * 0x85EBCA6Bu);
}

bool Describe(World::Impl& w, ActorTask& a, TypingTargetSpec& s, bool complete) {
    s = TypingTargetSpec{};
    // PC441ACE creates the big enemy's hit proxy directly, without a word
    // post. Its owning enemy supplies the single original typing target.
    if(w.typingReferenceActive)if(const auto* enemy=dynamic_cast<const EnemyTask*>(&a))
        if(enemy->anim.kind==9&&enemy->parent13A4)return false;
    if (a.typingStrike && a.typingPlayer != w.typingPlayer) return false;
    if (complete) a.typingPlayer = w.typingPlayer;
    if (w.typingReferenceActive && a.typingOriginType != 0xFFFFFFFFu && a.typingFlags == 0) return false;
    // The original gives words only to actors made with a word post. An enemy without one (origin type 0xFFFFFFFF, no
    // flags) is registered by the lock-on table too, e.g. the far zombie behind the first wave in Arcade stage 1,
    // and must not get a box of its own (TOD-DIFFERENCES #2: three boxes, not four).
    if (w.typingReferenceActive && a.typingOriginType == 0xFFFFFFFFu && a.typingFlags == 0 && dynamic_cast<const EnemyTask*>(&a)) return false;
    // Source4B16F2..1743 always routes both prop styles through4B26F0,
    // while flag200 explicitly bypasses that projection/script gate.
    if (w.typingReferenceActive) {
        if ((a.typingFlags & 0x00408000u) && !(a.typingFlags & 0x200u) &&
            !PropVisible(w, a.viewPos)) return false;
    } else if ((a.typingFlags & 0x00400000u) && !w.typingPropsEnabled) return false;
    // Source4B1719 sends hidden words through the same exception path as an
    // event camera: flag200 forces them, or prop-style words use4B26F0.
    if (w.typingReferenceActive &&
        ((a.typingFlags & 0x400u) || (w.runner && w.runner->camera.modeCur == 1)) &&
        !(a.typingFlags & 0x200u) &&
        (!(a.typingFlags & 0x00408000u) || !PropVisible(w, a.viewPos))) return false;
    for (Adapter adapter : kBossAdapters) {
        if (!adapter(w, a, s, false)) continue;
        if (s.boss && !s.retain) return false; // private creature descriptor / defeated boss
        if (!w.typingReferenceActive && (a.typingFlags & 0x00400000u) && !PropVisible(w, s.view)) return false;
        if (s.node >= 0 && !s.offscreenOk && !Visible(w, s.view)) s.node = -1;
        if (!s.retain && s.node < 0) return false;
        if (complete) {
            if (s.node < 0) return false;
            TypingTargetSpec delivered;
            adapter(w, a, delivered, true);
            return delivered.node >= 0;
        }
        if (s.retain && (!std::isfinite(s.view[0]) || !std::isfinite(s.view[1]) ||
                         !std::isfinite(s.view[2]) || s.view[2] >= -0.1f)) {
            // Keep the assigned phrase when the boss briefly passes behind the
            // camera. Its completed strike still waits for a visible weak point.
            memcpy(s.view, a.viewPos, 12);
            if (!std::isfinite(s.view[0]) || !std::isfinite(s.view[1]) ||
                !std::isfinite(s.view[2]) || s.view[2] >= -0.1f) {
                s.view[0] = s.view[1] = 0.0f;
                s.view[2] = -100.0f;
            }
        }
        return true;
    }
    // The reference game's leaping monkey (actor 0x31) keeps its word box while it jumps toward the player (behaviours
    // 14 / 15 / 17 set the 0x100 flag for the flight, which hid the box for ~20 frames each time). The box is only absent while
    // the monkey is hit and down: after a finished word it falls (behaviours 1 / 2), gets up, and the next box appears once
    // it walks on.
    uint32_t hiddenMask = 0x04008100u;
    if (w.typingReferenceActive && a.typingOriginType == 0x31)
        if (const auto* leaper = dynamic_cast<const EnemyTask*>(&a)) {
          if (leaper->anim.kind == 0x16) {
            // Skeleton 0x16 is the two-knife man (Arcade chapter 2, the roof before the first mission and the ground before the gate
            // key), not the chapter 1 storm-drain monkey (skeleton 0x19). The original keeps his box from the moment he appears,
            // through the drop, the leaps, the attack and the stagger: none of the monkey's hiding below applies.
            hiddenMask &= ~0x100u;
          } else {
            if (leaper->behaviour == 1 || leaper->behaviour == 2) return false;
            if (leaper->behaviour == 14 || leaper->behaviour == 15 || leaper->behaviour == 17) hiddenMask &= ~0x100u;
            // The attack jump (behaviours 9 / 12 / 13, flag 0x10000000 from take-off to landing) takes the box away once, for the
            // whole attack. Without this the box vanished only for the take-off (flag 0x100 until the take-off motion ended),
            // came back while the monkey was in the air and so flickered right before the hit.
            if ((leaper->behaviour == 9 || leaper->behaviour == 12 || leaper->behaviour == 13) && (a.flags34 & 0x10000000u)) return false;
          }
        }
    // Native hidden/death flags precede the actor-specific eligibility below.
    if (a.flags34 & hiddenMask) return false;
    if (auto* e = dynamic_cast<EnemyTask*>(&a)) {
        // These native sphere targets have one-hit callbacks and no HP or
        // EnemyAnim draw-state contract (birds, fish and flying weapons).
        const bool sphereThreat = e->fn == 0x0042E230 || e->fn == 0x0042E9D0 ||
                                  e->fn == 0x0042ED50 || e->fn == 0x0042FCA0 ||
                                  e->fn == 0x00431000 || e->fn == 0x00438730 || e->fn == 0x004460C0 || e->fn == 0x0043E880 ||
                                  e->fn == 0x0045A4F0 || e->fn == 0x00450780;
        if (sphereThreat) {
            // Special Keys drills 1 / 3: a zombie close to the camera throws from a hand that is outside the screen, and the
            // weapon only flies in after ~1 s. Its letter is there from the moment of the throw (the position is clamped
            // to the screen where the prompts are placed), not only once the axe is on screen.
            const bool earlyLetter = e->fn == 0x0045A4F0 && w.TypingDrillKeepsClaim();
            if (earlyLetter ? (e->typingRevision != 0 || !std::isfinite(e->viewPos[0]) || !std::isfinite(e->viewPos[1]) ||
                               !std::isfinite(e->viewPos[2]) || e->viewPos[2] >= -0.1f)
                            : (e->typingRevision != 0 || !Visible(w, e->viewPos))) return false;
            s.node = 1;
            s.danger = true;
            s.projectile = e->fn == 0x0045A4F0 || e->fn == 0x00450780 || e->fn == 0x0043E880;
            s.token = 0x730000u | (e->fn & 0xFFFFu);
            memcpy(s.view, e->viewPos, 12);
            if (complete) {
                TypingDeliver(a, 1);
                a.typingStrike = false;
            }
            return true;
        }
        if (e->civilian || dynamic_cast<CivTask*>(e) || e->bodyOf >= 0 || e->hp < 1 ||
            !(e->anim.drawFlags & 1) || dynamic_cast<Actor22Task*>(e)) return false;
        s.token = 0x700000u | (static_cast<uint32_t>(e->anim.kind) << 8);
        s.danger = e->target >= 0;
        // Choose a real, currently shootable node instead of assuming every
        // skeleton has the common zombie's node 2.
        const auto choose = [&](int i) {
            const EnemyNode* n = e->Node(i);
            if (!n || n->model == 0 || !(n->flags & 0x20) || (n->radius <= 0.0f && n->mesh == -1) || !Visible(w, n->hit)) return false;
            s.node = i;
            memcpy(s.view, n->hit, 12);
            return true;
        };
        if (!choose(2) && !choose(1)) {
            for (int i = 3; i < 32 && s.node < 0; ++i) choose(i);
        }
        // The original's word post has no screen test for an enemy (Todus 0x004B2C80 tests only the typing flags, hp +0x11C, the
        // targetable bit +0x34 & 1 and the scene state 0xA377C8): a zombie still outside the picture already carries its box, which
        // the poster spread clamps to the screen edge and which follows the zombie in. Chapter 1: the zombie chasing the woman at the
        // first pick-up shows its box from its spawn, 0.4 s before the pick-up's own. The box tracks the enemy's body point.
        bool outsideBox = false;
        if (s.node < 0 && w.typingReferenceActive && std::isfinite(e->viewPos[0]) && std::isfinite(e->viewPos[1]) &&
            std::isfinite(e->viewPos[2]) && e->viewPos[2] < -0.1f && !w.OnScreen(e->viewPos)) {
            for (int i : {2, 1}) {
                const EnemyNode* n = e->Node(i);
                if (!n || n->model == 0 || !(n->flags & 0x20) || (n->radius <= 0.0f && n->mesh == -1)) continue;
                s.node = i;
                memcpy(s.view, e->viewPos, 12);
                outsideBox = true;
                break;
            }
        }
        if (s.node < 0 && !(a.flags34 & 0x80)) {
            s.node = 1;
            memcpy(s.view, a.viewPos, 12);
        }
        // The zombie that jumps down from above (behaviour 26, Arcade chapter 1 after the monkey) is out of view while it lands,
        // below the camera; the original keeps its box up and typable all the way (the box sits on the screen edge).
        // Once its box has been shown, the first still-living, in-front node stands in for the off-screen hit node.
        if (w.typingReferenceActive && e->behaviour == 26 && a.typingBoxShown && (s.node < 0 || !Visible(w, s.view))) {
            for (int i : {2, 1}) {
                const EnemyNode* n = e->Node(i);
                if (n && n->model != 0 && (n->flags & 0x20) && std::isfinite(n->hit[0]) && std::isfinite(n->hit[1]) &&
                    std::isfinite(n->hit[2]) && n->hit[2] < -0.1f) {
                    s.node = i;
                    memcpy(s.view, n->hit, 12);
                    s.offscreenOk = true;
                    break;
                }
            }
        }
        if (s.node < 0 || (!outsideBox && !s.offscreenOk && !Visible(w, s.view))) return false;
        if (complete) {
            // Custom birds/fish/throwables use their own one-hit HP handler.
            // Ordinary zombies consume typingStrike inside EnemyCollectShots.
            const bool drillLeaper=w.cfg.portTyping&&e->typingOriginType==0x31&&
                ((w.cfg.eventMode==7&&w.cfg.gameType==2)||w.typingReferenceActive);
            if (!drillLeaper && e->fn != fn::kEnemy && e->fn != 0x00453290 && e->fn != 0x0045CD60) e->hp = 1;
            TypingDeliver(a, s.node);
        }
        return true;
    }
    if (auto* held = dynamic_cast<HeldTask*>(&a)) {
        if (w.typingReferenceActive && held->typingOriginType == 0x30 && held->typingFlags == 0) return false;
        if (held->hp < 1) return false;
        s.node = 1;
        s.danger = held->state != 10;
        s.projectile = s.danger;
        // One token for the whole life of the object: the throw changes `state`, but the word box above the holder's head and
        // on the flying barrel is the same box (same letter).
        s.token = 0x710000u;
        memcpy(s.view, held->viewPos, 12);
        if (!Visible(w, s.view)) return false;
        if (complete) {
            held->hp = 1;
            TypingDeliver(a, s.node);
            a.typingStrike = false;
        }
        return true;
    }
    // The supplied English PC reference gives words only to explicitly registered actors. A gun hit
    // callback alone does not qualify scenery, books, lamps or loose debris.
    if (a.typingOriginType != 0x41 || a.typingFlags == 0) return false;
    // Native barrels have two intact states; other one-hit props receive one word.
    const uint32_t words = a.typingMaxWords ? a.typingMaxWords : a.fn == 0x0046A580 ? 2u : 1u;
    if (a.typingRevision >= words) return false;
    // Registered collision-only level meshes have no native hit recipient.
    if ((a.flags34 & 0x10) && !(a.flags34 & 0x60)) return false;
    s.node = 1;
    s.token = 0x720000u | (a.fn & 0xFFFFu);
    memcpy(s.view, a.viewPos, 12);
    if (a.flags34 & 0x10) {
        float world[3];
        mx::GetTranslation(a.m150, world); // Hit_Register has already made this a world matrix.
        mx::Transform(w.cam.view, world, s.view);
    }
    if (!Visible(w, s.view)) return false;
    if (!w.typingReferenceActive && (a.typingFlags & 0x00400000u) && !PropVisible(w, s.view)) return false;
    if (complete) {
        TypingDeliver(a, s.node);
        a.typingStrike = false;
    }
    return true;
}

} // namespace

void World::Impl::SetTypingSpawnOrigin(ActorTask& actor, const SpawnRecord& record) {
    if (static const bool log = std::getenv("TOD_PICKUPLOG") != nullptr; log && record.params[0] >= 16 && record.params[0] <= 21)  // debug: every record whose byte 0 is a stocked item
        std::fprintf(stderr, "PICKREC f=%d stage=%d type=0x%X p0=%d p1=%d fn=%X\n", int(frame), int(cfg.eventMode), unsigned(record.type), int(record.params[0]), int(record.params[1]), unsigned(actor.fn));
    actor.typingOriginType = record.type;
    actor.typingOriginKind = record.type == 0x41 ? record.ParamS8(1) : -1;
    actor.typingFlags = 0;
    actor.typingWordStyle = static_cast<int16_t>(record.state);
    if (const auto* source = dynamic_cast<const SpawnTask*>(CurrentTask()))
        if (source->op == 0x0A) actor.typingWordStyle = static_cast<int16_t>(record.flags);
    if (record.type == 0x41) {
        actor.typingPickupItem = record.ParamS8(0);
        if (actor.typingPickupItem == kTypingOriginalRandomItem && cfg.typingOriginal) {
            // The lowest life count of the players in game (state 5), at most 5: Todus.exe 0x004674F0 reads the word at +0x06 of
            // every player (0xA12746 + 0x208 * i, beside the state at +0x02), not the stage's difficulty rank.
            int lowest = 5;
            for (const auto& p : player) if (p.state == 5) lowest = std::min<int>(lowest, p.lives);
            actor.typingPickupItem = TypingOriginalRollItem(cfg.eventMode, record.rot[0], lowest, Rand(0x004674F0) % 100);
        }
        if (static const bool log = std::getenv("TOD_PICKUPLOG") != nullptr; log)  // debug: komono spawns and their pickup item
            std::fprintf(stderr, "PICKUP f=%d stage=%d section=%d kind=%d item=%d fn=%X rot0=%d params %d %d %d %d %d %d %d %d\n", int(frame), int(cfg.eventMode), section,
                         int(actor.typingOriginKind), int(actor.typingPickupItem), unsigned(actor.fn), int(record.rot[0]),
                         int(record.params[0]), int(record.params[1]), int(record.params[2]), int(record.params[3]), int(record.params[4]), int(record.params[5]), int(record.params[6]), int(record.params[7]));
        // Reference tables 0x005B00D8 (word flags), 0x005AFF98
        // (generic task), and the constructor's source P0 != 0 check.
        // Kinds 0 and 37 have per-member conditions in their own constructors.
        // Kinds 19 (the pub door's route sign, P0 == 0), 25 and 56 create their word post in their own ctor case (Todus 0x455088 /
        // 0x45512B / 0x45562D: flags table 0x5B4070 and the game-type test, no P0 check); only the shared prologue (0x454D9E:
        // `cmp WORD [spawn task + 0x1F8], 0`, the sign-extended P0) skips records without an item. The original typed the pub door
        // sign in every run (Todus object flags 0x8400000A, route 0x00A395E4 = 1, scene 7 -> 25).
        if (record.ParamS8(0) == 0 && actor.typingOriginKind != 19 && actor.typingOriginKind != 25 && actor.typingOriginKind != 56) return;
        switch (actor.typingOriginKind) {
        case 4:  if (actor.fn == fn::kBreakable) actor.typingFlags = 0x00400018u; break;
        case 14: if (actor.fn == 0x00468180) { actor.typingFlags = 8; actor.typingWordStyle = 0; } break;  // the key / route sign: flags table 0x5B4070 = 8 (plain word, NOT the prop-style 0x10 one-key word); 0x200 is added by the key's own task at frame 0x81 (Todus 0x45AB40)
        case 19: if (actor.fn == 0x00468F00) actor.typingFlags = 0x208; break;  // the original shows its word in scene 7's door shot (camera mode 1): flag 0x200 bypasses the event-camera gate
        case 25: if (actor.fn == 0x00469AE0) actor.typingFlags = 8; break;
        case 34: if (actor.fn == 0x0046A580) actor.typingFlags = 0x00400018u; break;
        case 43: if (actor.fn == 0x0046CEA0) actor.typingFlags = 0x00400018u; break;
        case 56: if (actor.fn == 0x0046F090) actor.typingFlags = 8; break;
        default: break;
        }
        return;
    }
    // Preserve the original event actor's metadata without treating its helper
    // tasks as scenery targets. Native enemy/boss adapters still validate them.
    // Reference table 0x0059D4F8, indexed by event actor type.
    switch (record.type) {
    case 0x10: case 0x19: actor.typingFlags = 0x414; break;
    case 0x11: actor.typingFlags = 0x14; break;
    case 0x14: actor.typingFlags = 0x04040004; break;
    case 0x18: case 0x30: actor.typingFlags = 1; break;
    case 0x21: case 0x31: actor.typingFlags = 4; break;
    case 0x22: actor.typingFlags = 0x04000804; break;
    case 0x2D: actor.typingFlags = 0x04000C04; break;
    case 0x32: actor.typingFlags = 0x04204004; break;
    case 0x42: case 0x46: case 0x51: actor.typingFlags = 0x18; break;
    case 0x45: actor.typingFlags = 0x04080004; break;
    default: break;
    }
    if (actor.typingFlags != 0)
        actor.typingFlags |= typingReferenceActive && record.type == 0x10 ? 0x20000000u : 0x30000000u;
    if (typingReferenceActive && (record.type == 0x30 || record.type == 0x10)) {
        // PC441878..1909 /47EF30..EFDE consume authored header flags
        // into the separate word flags. Civilian20 selects a full word;
        // generic-enemy20 hides its post (e.g. the axe throwers' bodies).
        if (record.flags & 0x20u) {
            if (record.type == 0x10) actor.typingFlags = (actor.typingFlags & ~0x410u) | 8u;
            else actor.typingFlags |= 0x400u;
        }
        if (record.flags & 0x10000000u) actor.typingFlags |= 0x40u;
        else if (record.flags & 0x20000000u) actor.typingFlags |= 0x80u;
        else if (record.flags & 0x40000000u) actor.typingFlags |= 0x100u;
        if (record.flags & 0x80000000u) actor.typingFlags |= 0x04008000u;
    }
    if (record.type == 0x30 && record.ParamS8(1) == 4) actor.typingFlags |= 0x1000u;
}

void World::Impl::InitTypingSpawnOrigin(ActorTask& actor) {
    const auto* source = dynamic_cast<const SpawnTask*>(CurrentTask());
    if (source) SetTypingSpawnOrigin(actor, source->rec);
}

void World::Impl::TypingAttackTimer(int operation) {
    if (!cfg.portTyping) return;
    // Supplied English PC reference table 0x005E5320: difficulty rows, native rank columns.
    static constexpr int delays[5][16] = {
        {570,540,510,480,450,450,450,420,420,420,390,390,360,360,330,300},
        {480,480,450,420,420,420,420,390,390,360,360,330,330,300,270,240},
        {390,390,360,330,300,270,270,270,270,240,240,210,210,180,180,150},
        {360,330,300,270,270,240,240,240,240,240,210,210,180,180,150,150},
        {330,300,270,240,240,210,210,210,210,180,180,180,150,150,120,120}
    };
    switch (operation) {
    case 0: typingAttackDelay = 0; break;
    case 1: typingAttackDelay = std::max(0, typingAttackDelay - 1); break;
    case 2: {
        // TOTD 0x004376D0 applies the chapter rank cap as it reads the rank.
        if (cfg.gameType != 3 && cfg.eventMode == 0) rank = std::min(rank, 12);
        if (cfg.gameType != 3 && cfg.eventMode == 1) rank = std::min(rank, 14);
        const int difficulty = cfg.gameType == 2 || cfg.gameType == 3 ? 2 : std::clamp(cfg.difficulty, 0, 4);
        typingAttackDelay = delays[difficulty][std::clamp(rank, 0, 15)];
        if (std::getenv("TOD_ATKLOG")) std::fprintf(stderr, "atkdelay f%d rank %d difficulty %d gameType %d eventMode %d ref %d -> %d\n", int(frame), int(rank), difficulty, int(cfg.gameType), int(cfg.eventMode), int(typingReferenceActive), typingAttackDelay);
        break;
    }
    case 3: typingAttackDelay = std::max(120, typingAttackDelay); break;
    default: break;
    }
}

void World::Impl::ResetTyping() {
    typing.setProfilePath(false || 0 || cfg.savePath.empty() ? std::string{} : cfg.savePath+".typing.profile");
    typing.setPasswordUnlocks(uint8_t(TodRewardFlags(*this)));
    typing.reset();
    typing.setOriginalMode(cfg.typingOriginal,OriginalInventory());
    typing2.setProfilePath(false || 0 || cfg.savePath.empty() ? std::string{} : cfg.savePath+".typing.p2.profile");
    typing2.setPasswordUnlocks(uint8_t(TodRewardFlags(*this)));
    typing2.reset();
    typing2.setOriginalMode(cfg.typingOriginal,OriginalInventory(),OriginalInventory()?int(typing.originalProgress().unlocks()):-1);
    typingItemKeys[0] = typingItemKeys[1] = 0;
    typingCharacters2.clear(); typingCancel2 = typingWasReady2 = false;
    vsCpu.reset();
    vsCpuBossBarFrame = -1;
    vsCpuScene = -1;
    vsCpuBase[0] = vsCpuBase[1] = 0;
    vsCpuOutcome = 0;
    typingPositions2.clear(); typingCachedTargets2.clear(); typingPendingBoss2.clear();
    typingHud2 = {}; typingGradeProgress2 = 0; typingPlayer = 0; typingPlayed[0] = typingPlayed[1] = false;
    typingCharacters.clear();
    typingCancel = false;
    typingPositions.clear();
    typingCachedTargets.clear();
    typingPendingBoss.clear();
    typingWasReady = false;
    typingAttackDelay = 0;
    typingResultsActive = false;
    typingChapterChooser = {};
    typingGradeProgress = 0;
    typingQuestion.clear();
    typingQuestionSeconds = 0;
    typingEmperorAnswerWeight = 0;
    typingChallenge = {};
    typingHud = {};
    typingSavedRank = typingRankClears = 0;
    ++typingEpoch;
}
void World::Impl::RestoreTypingGameOptions() {
    if (!typingPreviousOptions.valid) return;
    cfg.difficulty = typingPreviousOptions.difficulty;
    cfg.livesSetting = typingPreviousOptions.lives;
    cfg.creditSetting = typingPreviousOptions.creditSetting;
    cfg.credits = typingPreviousOptions.credits;
    cfg.freePlay = typingPreviousOptions.freePlay;
    typingPreviousOptions.valid = false;
}

void World::Impl::TypingStep() {
    if (!cfg.portTyping) return;
    if (gameMode == 6 && !paused) TypingAttackTimer(1);
    VsCpuFrame();
    TypingPlayerStep();
    const bool stepSecond = player[1].state != 9 || typingWasReady2;
    if (stepSecond) {
        typingHud2.story = typingHud.story;
        SwapTypingPlayer();
        TypingPlayerStep();
        SwapTypingPlayer();
    }
    // Both prefix lengths belong to this input frame, including P2 on P1's screen.
    TypingWordHud(*this);
    if (stepSecond) {
        SwapTypingPlayer();
        TypingWordHud(*this);
        SwapTypingPlayer();
    }
    TypingOriginalHud(*this);
}

void World::Impl::SwapTypingPlayer() {
    using std::swap;
    swap(typing, typing2); swap(typingCharacters, typingCharacters2);
    swap(typingCancel, typingCancel2); swap(typingWasReady, typingWasReady2);
    swap(typingPositions, typingPositions2); swap(typingCachedTargets, typingCachedTargets2);
    swap(typingPendingBoss, typingPendingBoss2); swap(typingHud, typingHud2);
    swap(typingGradeProgress, typingGradeProgress2);
    typingPlayer ^= 1;
}

void World::Impl::TypingPlayerStep() {
    TypingDrillGameBeforeTargets(*this);
    if (!cfg.portTyping) return;
    typing.setRandomSource([this] { return static_cast<uint32_t>(Rand(0x004B05B0)); });
    typing.setFrameCounter(frameCounter2BAC);
    typing.setDifficulty(static_cast<TypingDifficulty>(std::clamp(cfg.difficulty,0,4)));
    {   // 0x004AD5E0: [0x005E569C] = 0x005895F8[difficulty] * 0.1 for game types 0 and 1, else 0.1
        constexpr float kScale[5] = {.6f, .8f, 1.f, 1.f, 1.f};
        typing.setWordScale(cfg.gameType == 0 || cfg.gameType == 1 ? kScale[std::clamp(cfg.difficulty, 0, 4)] * .1f : .1f);
    }
    typing.setMaximumNewWordsPerSync(1);
    const bool ready = Ready(*this);
    if (typingCancel || !ready || !typingWasReady) {
        if (typingCancel && ready) TypingWordCancelAudio(*this, typing.selectedSerial() != 0);
        typing.cancelSelection();
        typingCharacters.clear();
        typingCancel = false;
    }
    typingWasReady = ready;
    // 0x004376D0 caps the rank of chapters 1 and 2 only outside boss mode (game type 3)
    typing.setDynamicRank(std::min(rank, cfg.gameType == 3 ? 15 : cfg.eventMode == 0 ? 12 : cfg.eventMode == 1 ? 14 : 15));
    if (!ready) {
        typingItemKeys[typingPlayer] = 0;
        typingPositions.clear();
        return;
    }

    // Never dereference the previous frame's registration pointers until they
    // have been matched to a live task. Native hit lists can retain freed blocks.
    std::map<ActorTask*, uint32_t> live;
    std::map<uint32_t, ActorTask*> bySerial;
    std::vector<std::pair<uint32_t, ActorTask*>> actorOrder;
    for (Task* t : ts.Live()) {
        if (!t->alive || !t->serial || !t->data) continue;
        if (auto* a = dynamic_cast<ActorTask*>(t->data.get())) {
            live.emplace(a, t->serial);
            bySerial.emplace(t->serial, a);
            actorOrder.emplace_back(t->serial, a);
        }
    }
    // Source4B1623: closing the authored prop window explicitly cancels its
    // selected word, freeing the keyboard for the remaining enemy words.
    if (typingReferenceActive && !typingPropsEnabled) {
        const auto active = bySerial.find(typing.selectedSerial());
        if (active != bySerial.end() && (active->second->typingFlags & 0x00408000u)) {
            TypingWordCancelAudio(*this, true);
            typing.cancelSelection();
            typingCharacters.clear();
        }
    }
    // Completed boss phrases wait across closed jaws, shields and movement.
    // Every retry resolves the serial and validates the current native window.
    for (auto pending = typingPendingBoss.begin(); pending != typingPendingBoss.end();) {
        const auto found = bySerial.find(pending->first);
        TypingTargetSpec current;
        if (found == bySerial.end()) {
            pending = typingPendingBoss.erase(pending);
        } else if (!Describe(*this, *found->second, current, false)) {
            // An event camera or a temporarily hidden word does not cancel an
            // already completed phrase. Validate its phase once it returns.
            ++pending;
        } else if (!current.retain || Token(*this, *found->second, current) != pending->second) {
            pending = typingPendingBoss.erase(pending);
        } else if (current.node >= 0 && Describe(*this, *found->second, current, true)) {
            pending = typingPendingBoss.erase(pending);
        } else {
            ++pending;
        }
    }
    std::set<ActorTask*> registered;
    for (const Target& t : targets) {
        const auto found = live.find(t.obj);
        if (found != live.end()) registered.insert(t.obj);
    }
    // Word-post storage outlives temporary eligibility loss. Retain its text,
    // progress and slot until the actor or its damage-window identity changes.
    for (auto cached = typingCachedTargets.begin(); cached != typingCachedTargets.end();) {
        const auto actor = bySerial.find(cached->first);
        if (actor == bySerial.end() || Token(*this, *actor->second, cached->second.second) != cached->second.first.token)
            cached = typingCachedTargets.erase(cached);
        else ++cached;
    }
    const uint32_t selected = typing.selectedSerial();
    std::vector<TypingTarget> snapshot;
    typingPositions.clear();
    for (const auto& entry : actorOrder) {
        const uint32_t serial = entry.first;
        ActorTask& actor = *entry.second;
        TypingTargetSpec spec;
        const bool eligible = Describe(*this, actor, spec, false) && (registered.count(&actor) || spec.retain);
        auto cached = typingCachedTargets.find(serial);
        if (eligible) {
            TypingTarget target;
            target.serial = serial;
            target.token = Token(*this, actor, spec);
            target.chapter = std::clamp(cfg.eventMode + 1, 1, 6);
            target.boss = spec.boss;
            if (actor.typingOriginType == 0x30)
                if (const auto* enemy = dynamic_cast<const EnemyTask*>(&actor)) actor.typingWordStyle = enemy->hp;
            if (actor.typingFlags != 0 && typing.actorWordOverridesEnabled()) {
                if (actor.typingWordStyle == 1) actor.typingFlags |= 0x14u;
                if (actor.typingWordStyle == 2) actor.typingFlags |= 0x24u;
            }
            actor.typingBoxShown = true;
            target.projectile = (actor.typingFlags & 0x10u) != 0;
            target.flags = actor.typingFlags;
            target.forcedWord = spec.word;
            if (cached != typingCachedTargets.end() && cached->second.first.token != target.token) {
                typingCachedTargets.erase(cached);
                cached = typingCachedTargets.end();
            }
            if (cached == typingCachedTargets.end()) {
                if (typingCachedTargets.size() >= 14) continue;
                cached = typingCachedTargets.emplace(serial, std::make_pair(target, spec)).first;
            } else cached->second = std::make_pair(target, spec);
            float x = 320.0f - focal * spec.view[0] / spec.view[2];
            float y = 240.0f + focal * spec.view[1] / spec.view[2];
            if ((spec.token & 0xFFFF0000u) == 0x730000u && TypingDrillKeepsClaim()) {  // thrown weapon still off screen
                x = std::clamp(x, 40.0f, 600.0f);
                y = std::clamp(y, 40.0f, 440.0f);
            }
            typingPositions.emplace(std::make_pair(serial, target.token), std::array<float,2>{x, y});
        } else if (cached != typingCachedTargets.end()) cached->second.first.enabled = false;
        if (cached != typingCachedTargets.end()) snapshot.push_back(cached->second.first);
    }
    // The reference's global frame stamp permits one new word in task order.
    // Hidden entries keep their slots but never allocate their first word.
    const bool chooseWords = typingPlayer == 0 || !typingWasReady2;
    const bool hasPartner = player[1-typingPlayer].state != 9;
    const size_t newWords = typing.syncTargets(snapshot, hasPartner ? &typing2 : nullptr, chooseWords);
    typing.update(1.0 / 60.0, ready);
    if(ready)TypingDrillGameWordPoll(*this);
    if (newWords) TypingAttackTimer(2);
    // The actor tasks run after TaskHit and can end a selected damage phase
    // between display and the next input batch. Drop that stale batch instead
    // of charging errors against the newly assigned phase's phrase.
    if (selected != 0 && typing.selectedSerial() != selected) typingCharacters.clear();
    if (itemFlameFrames > 0) --itemFlameFrames;
    if (cfg.typingOriginal) {
        // 0x004ACDA0: some word-box task (table 0xA36A60, tag 0xDC) has a non-empty word (+0x98) - bosses and orbs count as well
        const bool hasTarget = typing.hasWord();
        for (unsigned slot = 0; slot < 4; ++slot) if ((typingItemKeys[typingPlayer] & (1u << slot)) && molotovCount < 0) {   // 0x004ACF30: A372B0 & 0x3C00 (a running molotov) refuses every item
            const auto item = typing.original().use(slot,hasTarget);
            if (item == TypingOriginalItem::GoldTranquilizer) {
                typingSavedRank = rank; typingRankClears += 2; rank = std::max(0,rank-6);
            } else if (item == TypingOriginalItem::MolotovCocktail || item == TypingOriginalItem::SulphuricAcid) {
                if (item == TypingOriginalItem::MolotovCocktail) { molotovCount = 0; itemFlameFrames = 1; } else { acidPhase = 0; acidFrames = 0; }  // 0x004ACF30: A372B0 |= 0x800, A372B4 = -1, 0x004B1370; the boss reads the flag (0x00418D40)
                typing.cancelSelection(); typingCharacters.clear();
            }
        }
    }
    typingItemKeys[typingPlayer] = 0;
    if (acidPhase >= 0 && cfg.typingOriginal) {
        // Sulphuric acid (task 0x004B1400, 0x004B13D0; state flag 0x20 locks the player's own typing): wait 6 frames, then
        // up to 6 frames selecting the next word (flag 4), then type and finish it (8 | 0x40), then 5 frames of rest.
        typingCharacters.clear();
        const bool selected = typing.selectedSerial() != 0;
        switch (acidPhase) {
        case 0:
            if (++acidFrames >= 6) { acidPhase = 1; acidFrames = 0; }
            break;
        case 1:
            if (++acidFrames < 6) {
                if (selected) { acidPhase = 2; break; }
                for (int pass = 0; pass < 2; ++pass) {
                    bool done = false;
                    for (const auto& pr : typing.prompts())
                        if (pr.boss == (pass == 1) && !pr.projectile && typing.canLock(pr.serial) && typing.selectSerial(pr.serial)) { done = true; break; }
                    if (done) break;
                }
            } else { acidPhase = 3; acidFrames = 0; }
            break;
        case 2:
            if (selected) {
                for (const auto& pr : typing.prompts())
                    if (pr.selected && pr.progress < pr.text.size()) typingCharacters += pr.text.substr(pr.progress);
            } else { acidPhase = 3; acidFrames = 0; }
            break;
        default:
            if (++acidFrames >= 5) acidPhase = -1;
        }
    }
    if (molotovCount >= 0 && cfg.typingOriginal) {
        // Molotov (0x004ACDE0 -> 0x004B1370, every frame while flag 0x800 of 0xA372B0 is set): the player's state gets the
        // select (4), type (8) and finish (0x40) flags (0x004B12D0 / 0x004B12F0), so 0x004B1E60 types the next word's
        // characters (0x004B2CE0 mode 1 reads the expected one) and completes it, one word per frame. A frame without a
        // selected word counts (0x00834A00); past 0x3C the flags are cleared (0x004B1350) and the effect is over.
        const bool selected = typing.selectedSerial() != 0;
        if (!selected) ++molotovCount;
        // 0x004ACDE0: with 0x00A39F94 (the letterbox state, w.letterbox) not 2 (bars open or closing, a scene) the original calls
        // 0x004B1350 and drops the effect at once instead of running 0x004B1370.
        if (letterbox != 2 || molotovCount > 0x3C) {
            molotovCount = -1;
            itemFlameFrames = 0;
        } else {
            itemFlameFrames = 1;
            const auto prompts = typing.prompts();
            const TypingPrompt* pick = nullptr;
            if (selected) {
                for (const auto& pr : prompts) if (pr.selected) pick = &pr;
            } else {
                for (int pass = 0; pass < 2 && !pick; ++pass)  // ordinary enemies first, then boss words (orbs)
                    for (const auto& pr : prompts)
                        if (pr.boss == (pass == 1) && !pr.projectile && typing.canLock(pr.serial)) { pick = &pr; break; }
                if (pick && !typing.selectSerial(pick->serial)) pick = nullptr;
            }
            if (pick && pick->progress < pick->text.size()) typingCharacters += pick->text.substr(pick->progress);
        }
    }

    if (!typingCharacters.empty()) typing.setKeyObserver([this](unsigned char expected, bool mistake) {
        TypingKeyAudio(*this, mistake);
        if (expected && TypingDrillGameActive(*this)) TypingDrillGameTypedKey(*this, expected, mistake);
        if (expected) DrillLetterHit(*this, mistake);
    });
    auto deliverBatch = [&](std::string_view text) {
        // Completion removes its prompt from the controller. Preserve the
        // authored word width for40A150's glass grid before accepting input.
        const auto priorPrompts=typingReferenceActive?typing.prompts():std::vector<TypingPrompt>{};
        typing.setForeignSelection(hasPartner && cfg.vsCpuOpponent < 0 ? typing2.selectedSerial() : 0);   // VS CPU: both slots may hold one word
        const auto completed = typing.typeCharacters(text, true);
        if (typing.lastMistypeSerial()) {
            const auto target = typingCachedTargets.find(typing.lastMistypeSerial());
            if (hasPartner && target != typingCachedTargets.end() && (target->second.first.flags & 0x00200000u)) {
                // Magician's accuracy penalty clears the shared posts for both typists.
                typing2.discardActiveWords();
                typingCharacters2.clear();
            }
            TypingDrillGameMistype(*this,typing.lastMistypeSerial());
            TypingBoss5Mistype(*this, typing.lastMistypeSerial(), typingPlayer);
            TypingWordMistakeHud(*this, typing.lastMistypeSerial());
        }
        if (static const bool tour = std::getenv("TOD_ITEMTOUR") != nullptr; tour) {  // debug: show every pickup card in turn, one per 200 frames (TOD_ITEMTOUR=2: alternate the players)
            static int shown = 0, last = -1000;
            if (int(frame) - last >= 200) { last = int(frame); { static const bool both = std::getenv("TOD_ITEMTOUR")[0] == '2'; const int item = 1 + shown++ % 21; TypingOriginalPickup(*this, both ? item & 1 : typingPlayer, item); } }
        }
        for (const TypingCompletion& done : completed) {
            const auto found = bySerial.find(done.serial);
            if (found == bySerial.end()) continue;
            ActorTask& actor = *found->second;
            TypingTargetSpec current;
            if (!Describe(*this, actor, current, false) || Token(*this, actor, current) != done.token) continue;
            // A completed phrase is claimed even when a boss is still waiting to
            // expose its weak point. The partner keeps their keystroke statistics.
            if (hasPartner && typing2.retireTarget(done.serial, done.token)) typingCharacters2.clear();
            TypingDrillGameWordComplete(*this,done);
            TypingAttackTimer(2);  // original completed-word paths 0x004B1E60
            if (current.retain && current.node < 0) {
                typingPendingBoss[done.serial] = done.token;
            } else if (!Describe(*this, actor, current, true)) {
                continue;
            }
            if (actor.typingPickupItem != 0) {
                TypingOriginalPickup(*this,typingPlayer,actor.typingPickupItem);
                actor.typingPickupItem = 0;
            }
            if (cfg.vsCpuOpponent >= 0) {
                const int bonus = int(TypingRankBonus(done.rank));
                const int total = static_cast<int>(std::min<uint64_t>(done.points, 100000));
                VsCpuAddWord(typingPlayer, std::max(0, total - bonus), std::min(bonus, total));
            } else {
                AddScore(typingPlayer, static_cast<int>(std::min<uint64_t>(done.points, 100000)));
            }
            constexpr unsigned rankProgress[] = {40,30,20,20,20};
            const unsigned grade = static_cast<unsigned>(done.rank);
            if (grade < 5) {
                typingGradeProgress += rankProgress[grade];
                if (typingGradeProgress >= 100) {
                    rank = std::min(15, rank+1);
                    typingGradeProgress = 0;
                }
            }
            if (done.lifeReward) {
                const auto reward = TypingAddLife(player[typingPlayer].lives);
                player[typingPlayer].lives = reward.lives;
                if (reward.basePoints) typing.addBasePoints(reward.basePoints);
            }
            const auto prompt=std::find_if(priorPrompts.begin(),priorPrompts.end(),[&](const auto& candidate) {
                return candidate.serial==done.serial && candidate.token==done.token;
            });
            TypingWordCompleteHud(*this,done,prompt==priorPrompts.end()?std::string_view{}:std::string_view(prompt->text));
        }
    };
    auto deliver=[&](std::string_view text) {
        if(!TypingDrillGameActive(*this)){deliverBatch(text);return;}
        for(size_t i=0;i<text.size()&&TypingDrillGameRunning(*this);++i) {
            deliverBatch(text.substr(i,1));
            if(typing.lastMistypeSerial())break;
        }
    };
    size_t first = 0;
    for (size_t i = 0; i < typingCharacters.size(); ++i) {
        if (typingCharacters[i] != '\x1b') continue;
        deliver(std::string_view(typingCharacters).substr(first, i - first));
        TypingWordCancelAudio(*this, typing.selectedSerial() != 0);
        typing.cancelSelection();
        first = i + 1;
    }
    deliver(std::string_view(typingCharacters).substr(first));
    typingCharacters.clear();
}

// Boss words in the shared cache that carry no authored phrase (quiz answers keep theirs).
static std::vector<uint32_t> TypingBossWords(const std::map<uint32_t, std::pair<TypingTarget, TypingTargetSpec>>& cache) {
    std::vector<uint32_t> serials;
    for (const auto& entry : cache) if (entry.second.second.boss && !entry.second.first.forcedWord) serials.push_back(entry.first);
    return serials;
}

// Original (observed on the Todus.exe Arcade run): a boss that hits the player loses its word box (it staggers back) and shows
// a NEW word when it attacks again; with the port's shared cache the old word came back unchanged. Ordinary enemies (the monkey
// included) keep their word box after a hit; only a continue clears it.
void World::Impl::TypingPlayerHit(int p, uint32_t attackerSerial) {
    typingLastAttacker[p] = attackerSerial;
    if (!typingReferenceActive || p < 0 || p > 1) return;
    const bool swap = p != typingPlayer;
    if (swap) SwapTypingPlayer();
    // An ordinary enemy with a word box of its own hits: the bosses keep their words. A boss's mount / bat / rider is no such target.
    const auto cached = attackerSerial ? typingCachedTargets.find(attackerSerial) : typingCachedTargets.end();
    const bool zombie = cached != typingCachedTargets.end() && !cached->second.second.boss;
    if (!zombie) for (uint32_t serial : TypingBossWords(typingCachedTargets)) typing.discardWord(serial);
    if (swap) SwapTypingPlayer();
}

// Original: accepting a continue kills the zombie that dealt the last hit, with no word typed and no points; a boss is not
// damaged, its word box is only cleared.
void World::Impl::TypingContinue(int p) {
    const uint32_t attackerSerial = typingLastAttacker[p];
    typingLastAttacker[p] = 0;
    if (!typingReferenceActive || p < 0 || p > 1) return;
    const bool swap = p != typingPlayer;
    if (swap) SwapTypingPlayer();
    for (uint32_t serial : TypingBossWords(typingCachedTargets)) typing.discardWord(serial);
    if (attackerSerial) {
        const auto cached = typingCachedTargets.find(attackerSerial);
        const bool cachedBoss = cached != typingCachedTargets.end() && cached->second.second.boss;
        for (Task* t : ts.Live()) {
            if (!t->alive || t->serial != attackerSerial || !t->data) continue;
            auto* actor = dynamic_cast<ActorTask*>(t->data.get());
            auto* enemy = dynamic_cast<EnemyTask*>(actor);
            // The word cache drops a boss's entry while its word box is hidden (e.g. right after its landing hit), so ask the
            // actor itself: a boss must never get the zombie's free word strike.
            bool boss = cachedBoss;
            if (actor && !boss)
                for (Adapter adapter : kBossAdapters) {   // Describe() says "no" for a boss with a hidden box, so ask the adapters
                    TypingTargetSpec probe;
                    if (adapter(*this, *actor, probe, false) && probe.boss) { boss = true; break; }
                }
            if (!actor || !enemy || boss || enemy->civilian || enemy->hp < 1) break;
            // The chapter 1 storm-drain monkey is actor 0x31 with skeleton 0x19 (the two-knife man, skeleton 0x16, is another actor).
            const bool monkey = actor->typingOriginType == 0x31 && enemy->anim.kind == 0x19;
            // A zombie that dies from the continue must not get a replacement word for the frames before its death; the
            // leaping monkey (several hit points) staggers back and keeps its box slot for a new word.
            if (!monkey) typing.retireWord(attackerSerial); else typing.discardWord(attackerSerial);
            TypingTargetSpec spec;
            if (!Describe(*this, *actor, spec, true)) {   // no visible node (it stands at the camera): strike its body node
                // The storm-drain monkey has several hit points: the continue only clears its word box (it staggers back and attacks
                // again); every other zombie has one and simply dies.
                if (!monkey) enemy->hp = 1;
                TypingDeliver(*actor, 1);
            }
            break;
        }
    }
    typingCharacters.clear();
    if (swap) SwapTypingPlayer();
}

bool World::PortTypingActive() const { return impl_->cfg.portTyping && impl_->gameMode == 6; }
bool World::PortSelectScreenActive() const { return impl_->gameMode == 6 && impl_->subState == 2 && (impl_->flags5900 & 0x18) == 0x18; }
bool World::PortTutorialActive() const { return impl_->cfg.portTyping && impl_->cfg.eventMode == 8 && impl_->gameMode == 6; }
bool World::PortTutorialFreeWords() const { return PortTutorialActive() && impl_->tutorial.fullScene; }
bool World::PortTutorialIsoKey() const { return PortTutorialActive() && KeyLayoutHasIsoKey(KeyLayout(impl_->tutorial.layout)); }
void World::SetKeyLayout(int layout) { impl_->tutorial.layout = layout; }
void World::TodDemoAbort() {
    if (!TodDemoActive()) return;
    impl_->Sound(0x121A9);
    impl_->front.todDemo = false;
    impl_->front.modeRequest = 3;
}
bool World::TodDemoActive() const { return impl_->front.todDemo && impl_->gameMode == 6 && impl_->subState == 2; }

bool World::Impl::CanTypeCutsceneSkip() const {
    const bool story = (cfg.eventMode >= 0 && cfg.eventMode < 6) || cfg.eventMode == 9;
    return cfg.portTyping && story && typingAttractDemo < 0 && gameMode == 6 && subState == 2 &&
           !paused && !typingResultsActive && !stageResults.shown && !canShoot &&
           runner && runner->skippable && !runner->skipping;
}

bool World::StartTypingAttract(int demoIndex, std::string* error) {
    // English PC demo table59390C: authored stage/scene pairs,1536 ticks each.
    static constexpr int stages[] = {0,1,3}, scenes[] = {4,28,5};
    static constexpr uint32_t music[] = {0x10000001u,0x10000000u,0x10000010u};
    const int index = ((demoIndex%3)+3)%3;
    if (!impl_->typingReference.Available()) {
        if (error) *error = "The prepared Typing bank is required for its attraction preview.";
        return false;
    }
    if (!impl_->LoadStageTable(stages[index],error,0,1)) return false;
    WorldConfig c;
    c.eventMode=stages[index]; c.scene=scenes[index]; c.gameMode=6;
    c.portTyping=true; c.typingOriginal=false; c.playerState[0]=0; c.playerState[1]=9;
    c.freePlay=true; c.creditSetting=-1; c.livesSetting=5;
    c.seedCounter=0; c.demoIndex=index;
    impl_->frontEnd=false; impl_->typingAttractDemo=index;
    impl_->StartStage(c);
    impl_->rank=7; impl_->rankTimerOn=false;
    impl_->sounds.clear(); impl_->Sound(music[index]|kTypingSoundFlag);
    return true;
}
bool World::PortConfigEditorEntryView() const { return impl_->tutorial.config&&impl_->tutorial.config->State()==EditorState::EntryView; }
bool World::PortConfigEditorActive() const { return impl_->tutorial.config!=nullptr; }
bool World::PortTypingNameActive() const { return TypingReportNameActive(*impl_)||TypingDrillNameActive(*impl_)||impl_->tutorial.config!=nullptr; }  // Configuration Mode takes UTF-8 text and Escape like a record name
int World::PortTypingNameStage() const {
    if (const int stage=TypingReportNameStage(*impl_)) return stage;
    const auto& ui=impl_->typingDrill.nameUi;
    if (TypingDrillNameActive(*impl_)) return ui.confirmation==0 ? 1 : ui.confirmation==2 ? 2 : 3;   // confirmation: 1 Yes, 2 No
    return 0;
}
int World::PortTypingDrillPage() const {   // which Drill result-book page waits for a key: 1 a page to turn, 3 the description page, 2 the "practice the weak keys?" question
    const auto& w=*impl_;
    if (w.gameMode==4&&w.front.menuPage==12&&w.typingDrill.view==1&&w.typingDrill.game&&
        w.typingDrill.game->TypingDrillGame().phase==TypingDrillGamePhase::Instructions) return 3;   // the description page: Enter starts
    if (w.gameMode!=4||w.front.menuPage!=12||w.typingDrill.view!=2||w.typingDrill.bookUi.kind!=0) return 0;
    const auto& ui=w.typingDrill.bookUi;
    if (ui.phase<=2) return ui.ticks==0&&(ui.phase<2||ui.nameDone)?1:0;
    return ui.phase==4?2:0;
}
int World::PortTypingCoinPage() const {   // task 0x4A0B20 (Tod_e 0x0049F960): state 0 = coins, 1 / 2 = scroll; Enter (buttons & 8) is ignored for the first 20 ticks
    const auto& s=impl_->typingCoinScreen;
    if (!s.active||s.age<=20) return 0;
    return s.state==0 ? 1 : s.state<=2 ? 2 : 0;
}
bool World::PortTypingReportActive() const { return TypingReportActive(*impl_); }
bool World::PortTypingDrillActive() const { return TypingDrillInputActive(*impl_); }
std::pair<std::string, size_t> World::PortTypingDrillPrompt() const {
    const auto& drill = impl_->typingDrill;
    if (impl_->gameMode == 4 && impl_->front.menuPage == 12 && drill.game) {   // the zombie exercises run in a World of their own
        const PortTypingPrompt* pick = nullptr;
        const auto prompts = drill.game->PortTypingPrompts(0);
        for (const auto& p : prompts)
            if (p.progress < p.text.size() && !p.waiting && (!pick || p.selected)) pick = &p;
        return pick ? std::pair<std::string, size_t>{pick->text, pick->progress} : std::pair<std::string, size_t>{};
    }
    if (impl_->gameMode != 4 || impl_->front.menuPage != 12 || drill.view != 1 || !drill.controller.running()) return {};
    return {std::string(drill.controller.prompt()), size_t(drill.controller.progress())};
}

void World::PortTypingInput(const std::string& text, bool cancel, int player) {
    if (player < 0 || player > 1) return;
    if (player == 1 && impl_->cfg.vsCpuOpponent >= 0) return;   // VS CPU: the CPU slot ignores the keyboard (0x4B2D32)
    if (player == 0 && QueueTypingDrillText(*impl_,text,cancel)) return;
    if (player == 1) impl_->SwapTypingPlayer();
    struct Restore { Impl* w; int player; ~Restore() { if (player == 1) w->SwapTypingPlayer(); } } restore{impl_.get(),player};
    if (player == 0 && (QueueTypingChapterNameText(*impl_, text) || QueueTypingReportText(*impl_, text))) return;
    // Cut scene skipping is Enter (see play.cpp), as in the original; typed letters do nothing meanwhile.
    if (impl_->CanTypeCutsceneSkip()) return;
    if (PortTypingActive() && (cancel || !text.empty())) impl_->typingChallenge.keyActivity = true;
    if (cancel) {
        impl_->typingCharacters.clear();
        impl_->typingCancel = true;
        return;
    }
    if (!Ready(*impl_)) {
        impl_->typingCharacters.clear();
        return;
    }
    if (impl_->typing.selectedSerial() != 0 && text.find('\x1b') == std::string::npos) {
        const auto shown = PortTypingPrompts(player);
        const bool selectionShown = std::any_of(shown.begin(), shown.end(), [&](const auto& prompt) {
            return prompt.serial == impl_->typing.selectedSerial() && prompt.selected && !prompt.waiting;
        });
        if (!selectionShown) {
            // Actor tasks can hide a selected word after the input snapshot.
            // A key aimed at another visible word must not become a mistake
            // if that earlier selection reappears during the next update.
            impl_->typingCharacters.clear();
            return;
        }
    }
    constexpr size_t kMaxQueued = 256;
    const size_t room = kMaxQueued - std::min(kMaxQueued, impl_->typingCharacters.size());
    impl_->typingCharacters.append(text, 0, std::min(room, text.size()));
}

int World::VsCpuOutcome() const { return impl_->vsCpuOutcome; }

std::vector<PortTypingPrompt> World::PortTypingPrompts(int player) const {
    if (impl_->typingDrill.view == 1 && impl_->typingDrill.game) return impl_->typingDrill.game->PortTypingPrompts(player);  // the drill runs in its own World (ctl state / autotype)
    std::vector<PortTypingPrompt> result;
    if (player < 0 || player > 1 || !PortTypingActive() || impl_->player[player].state != 5 || impl_->paused) return result;
    const bool currentPlayer = player == impl_->typingPlayer;
    const auto& controller = impl_->TypingController(player);
    const auto& positions = currentPlayer ? impl_->typingPositions : impl_->typingPositions2;
    const auto& pendingBoss = currentPlayer ? impl_->typingPendingBoss : impl_->typingPendingBoss2;
    std::map<uint32_t, ActorTask*> live;
    for (Task* t : impl_->ts.Live()) {
        if (t->alive && t->serial && t->data)
            if (auto* actor = dynamic_cast<ActorTask*>(t->data.get())) live.emplace(t->serial, actor);
    }
    const auto current = [&](uint32_t serial, uint32_t token) {
        const auto task = live.find(serial);
        TypingTargetSpec spec;
        return task != live.end() && Describe(*impl_, *task->second, spec, false) && Token(*impl_, *task->second, spec) == token;
    };
    for (const TypingPrompt& p : controller.prompts()) {
        if (!current(p.serial, p.token)) continue;
        const auto at = positions.find({p.serial, p.token});
        if (at == positions.end()) continue;
        PortTypingPrompt view;
        static_cast<TypingPrompt&>(view) = p;
        view.x = at->second[0];
        view.y = at->second[1];
        if (const auto task = live.find(p.serial); task != live.end()) view.civilian = dynamic_cast<CivTask*>(task->second) != nullptr;
        if (p.source && impl_->typingQuizCorrect)
            for (const char* answer : impl_->typingQuizAnswers) if (answer == p.source) { view.quizAnswer = true; view.quizCorrect = p.source == impl_->typingQuizCorrect; }
        result.push_back(std::move(view));
    }
    for (const auto& pending : pendingBoss) {
        if (!current(pending.first, pending.second)) continue;
        const auto at = positions.find({pending.first, pending.second});
        if (at == positions.end()) continue;
        PortTypingPrompt view;
        view.serial = pending.first;
        view.token = pending.second;
        view.text = "READY - WAITING FOR OPENING";
        view.boss = true;
        view.waiting = true;
        view.x = at->second[0];
        view.y = at->second[1];
        result.push_back(std::move(view));
    }
    return result;
}

TypingStats World::PortTypingStats(int player) const { return impl_->TypingController(std::clamp(player,0,1)).stats(); }
std::string World::PortTypingQuestion() const { return impl_->typingQuestion; }
float World::PortTypingQuestionSeconds() const { return impl_->typingQuestionSeconds; }
TypingRulesOptions World::PortTypingOptions() const { return impl_->cfg.typingOptions; }

namespace {
struct TypingResultTask : SpawnTask {
    int phase = 0, remaining = 0;
    float alpha = 0;
    bool two = false;   // Tod_e 0x491ED1: more or fewer than one player (and no network game) = the two-column result
};
}

bool World::Impl::SpawnTypingFlow(Task& task, SpawnTask& spawn) {
    if (!cfg.portTyping || !typingReferenceActive) return false;
    const SpawnRecord record = spawn.rec;
    if (record.type == 0x64) {
        const int state = spawn.op == 0x0A ? static_cast<int16_t>(record.flags) : static_cast<int16_t>(record.state);
        int& branch = runner->camera.routeBranch;
        if (state == 0) branch = static_cast<int16_t>(rescueTotal) == static_cast<int16_t>(civTotal) ? 1 : 0;
        else if (state == 1) branch = 0;
        else if (state == 2) {
            branch = typing.stats().points < 100000 ? 1 : 0;
        }
        ts.KillCurrent();
        return true;
    }
    if (record.type == 0x65) {
        // 0x00423A20 returns normally: unlike HOD2's same-numbered actor it
        // remains live and recomputes the weighted ending branch every frame.
        spawn.fn = 0x00423A20;
        task.fn = WorldTramp<&Impl::TaskTypingFlow>;
        TaskTypingFlow(task);
        return true;
    }
    if (record.type == 0x61 && cfg.vsCpuOpponent >= 0) {
        // VS CPU has no result screen: the score compare (winner's life, chapter bit, save), then back to the opponent select
        VsCpuChapterEnd();
        front.vsSel.returning = true;
        SoundStopAll();
        front.modeRequest = 4;
        ts.KillCurrent();
        return true;
    }
    if (record.type == 0x61) {
        auto result = std::make_unique<TypingResultTask>();
        result->rec = record;
        result->op = spawn.op;
        result->fn = 0x00492860;
        result->two = players != 1 && player[1].state != 9;
        const int chapter = std::clamp(cfg.eventMode, 0, 9);
        typing.finishChapter(static_cast<TypingDifficulty>(std::clamp(cfg.difficulty, 0, 4)),
                             static_cast<uint32_t>(std::max<int>(0, rescueCount[chapter])));
        if (player[1].state != 9) typing2.finishChapter(static_cast<TypingDifficulty>(std::clamp(cfg.difficulty,0,4)),
                             static_cast<uint32_t>(std::max<int>(0,rescueCount[chapter])));
        VsCpuChapterEnd();
        typingResultsActive = true;
        stageResults.shown = true;
        typing.syncTargets({});
        typingCharacters.clear();
        flags5900 |= 0x10;
        attackers = 2;  // Original result initializer491F56 writes shared counterA34D26.
        Sound(0x80000000u);
        task.data = std::move(result);
        task.fn = WorldTramp<&Impl::TaskTypingFlow>;
        TaskTypingFlow(task);
        return true;
    }
    if (record.type == 0x68 || record.type == 0x69 || record.type == 0x6A || record.type == 0x6B) {
        Note("original typing lesson actor " + std::to_string(record.type) + " requires its lesson mode");
        ts.KillCurrent();
        return true;
    }
    return false;
}

void World::Impl::TaskTypingFlow(Task& task) {
    if (task.As<SpawnTask>().rec.type == 0x65) {
        runner->camera.routeBranch = static_cast<int>(TypingEmperorEndingBranch(typingEmperorAnswerWeight));
        return;
    }
    auto& result = task.As<TypingResultTask>();
    // One-player reference driver492860: fades, category reveals, total,
    // grade presentation, optional ranking entry, then the closing frames.
    switch (result.phase) {
    case 0:
        result.alpha += 0.02f;
        if (result.alpha >= 1.0f) {
            result.alpha = 1.0f;
            result.phase = 1;
            result.remaining = result.two ? 347 : 247; // category delays215 + final readiness frame + 31-frame tail (two players: 0x4907E0 waits 0x82, not 0x1E)
            TypingSound(0x10000003u);
        }
        break;
    case 1:
        if (--result.remaining == 0) { result.phase = 2; result.remaining = result.two ? 314 : 86; }
        break;
    case 2:
        if (result.two && result.remaining == 314 - 254 + 1) {
            // 0x4913B0 (state 2 sub-state 7): the better side (both when equal) is given a life, or 150 base points when it has five
            uint64_t points[2];
            for (int p = 0; p < 2; ++p) points[p] = std::min<uint64_t>(9999, TypingController(p).chapterScore().total());
            for (int p = 0; p < 2; ++p) {
                if (points[p] < points[1 - p]) continue;
                const auto reward = TypingAddLife(player[p].lives);
                player[p].lives = reward.lives;
                if (reward.basePoints) TypingController(p).addBasePoints(reward.basePoints);
            }
        }
        if (--result.remaining == 0) {
            // two players: the card (WIN / LOSE, life bonus) ends in state 4, the grade presentation of state 3 is skipped (0x4912DB)
            if (result.two) { result.phase = 4; attackers = 1; }
            else { result.phase = 3; result.remaining = 407; }
        }
        break;
    case 3:
        if (--result.remaining == 0) { result.phase = 4; attackers = 1; }
        break;
    case 4:   // 0x00491A30: the chapter's points against the AC Chapter Result ranking, a name when they make the top ten
        if (BeginTypingChapterName(*this)) { result.phase = 5; break; }
        result.phase = 6; result.remaining = 3; break;
    case 5:
        if (TypingChapterNameFrame(*this)) { result.phase = 6; result.remaining = 3; }
        break;
    case 6:
        if (--result.remaining == 0) result.phase = 7;
        break;
    case 7:
        result.alpha -= 0.02f;
        if (result.alpha < 0) { result.alpha = 0; result.phase = 8; }
        break;
    case 8: result.phase = 9; break;
    case 9: result.phase = 10; break;
    case 10:
        flags5900 &= ~0x10u;
        runner->flags[0xFE] = 1;
        attackers = 0;
        typingResultsActive = false;
        hud.menuPanels.clear();
        hud.menuText.clear();
        ts.KillCurrent();
        return;
    default: return;
    }
    DrawTypingChapterResults(*this,result.phase,result.remaining,result.alpha,result.two);
}

} // namespace game
