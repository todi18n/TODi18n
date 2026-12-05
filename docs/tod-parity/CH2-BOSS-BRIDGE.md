## Chapter 2 boss bridge (s60)

In the original the Hierophant (Arcade chapter 2 end fight) stands on a plank bridge; the port showed him over bare water. The bridge is 30
"raft" planks (actor type 0x15, `TaskRaft` 0x004418C0, step 10 along z) whose record carries TOD's model id 6036. The importer leaves actor 0x15's
parameters alone, so the port drew native 6036 (`char_adv04`, never loaded) and every plank was skipped. `SourceModel(6036)` = 0x16E0
(`komono_boss2`); the raft spawn now maps the id (world_st2_water.cpp). Found with `HOTD2_SKIPLOG=1` (the skipped model's task fn 4418C0) and a
temporary log at the spawn. Boss mode's Hierophant scene has no rafts, so it was never affected.
