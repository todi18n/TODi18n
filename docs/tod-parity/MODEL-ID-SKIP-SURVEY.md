# Skipped-model survey of a full Arcade warp run (s60, 2026-11-14)

Run: `HOTD2_SKIPLOG=1 HOTD2_SKIPCOUNT=1 HOTD2_WARP=16 HOTD2_AUTOTYPE=1 start_port.sh --arcade 1` (two passes over all chapters). `SKIP` lines now
end in `src N` = `typingReference.SourceModel(model)` (0 = no mapping). **A positive `src` does NOT mean the id is a TOD id**: `SourceModel` is keyed by
TOD source ids, and a native id often collides with an unrelated key (char_adv04 699 -> eff_boss6 650), so a generic "draw SourceModel(skipped id)"
fallback was tried and dropped. The raft planks (`CH2-BOSS-BRIDGE.md`) were a real TOD id only because the record field is a model id the importer
skips.

Sustained skips (n >= 64) after the bridge fix, by drawing task (none verified against the original yet):

| task fn | skipped native file | note |
|---|---|---|
| 0x433A10, 0x48FE90, 0x49B260, 0x467E50 (0x1794/0x1795 are the planks, fixed) | char_adv04 | HOTD2 actors TOD replaces (see MODEL-ID-AUDIT "Not covered") |
| 0x471FA0, 0x4724A0, 0x48A920 | frog_gold, item_dia, hito_mario | same list |
| 0x46C570 (model 0x17C6) | garasu | chapter 2, first frame 575: glass/window? unchecked |
| 0x46D850 | komono_7 (0x1064.., 0x1074..) | frame 135 on, chapter 1: unchecked |
| 0x4533F0 | znsam2 0x1F02 | frame 136 on: unchecked |
| 0x46FE00, 0x467E50 (komono_st1b), 0x46F350 | komono_kanban / komono_st1b | frame 14723 on: unchecked |
| 0x46A580 / 0x46AD20 | dolam 0xA50 / 0xA55 | boss-2 related (boss2_hane), 130k skipped draws: unchecked |
| 0x43F5C0 | mouse | not loaded in chapter 1 either way |

Next: compare these against the original (Wine, `warp=` ini) at the frames listed, starting with garasu, dolam and the 0x1F02 draw.
