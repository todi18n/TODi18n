#pragma once
#include <initializer_list>
#include <utility>
// Camera ids of TOD against the HOTD2 constants the task code was written with (docs/tod-parity/CAMERA-IDS.md).
namespace game {

// The running camera id a task of the original tests for HOTD2's camera `native`: with the typing reference every script camera runs as
// 0x4000 + TOD's id (the CAMLOG of a full Arcade run shows no other), and `todId` is the constant Todus.exe's counterpart of the task
// compares with (tools/camdiff.py pairs the two executables' functions; the table is in docs/tod-parity/CAMERA-IDS.md).
inline int Cam(bool tod, int native, int todId) { return tod ? 0x4000 + todId : native; }
// A camera id an authored record or script operand names, against the running camera. The importer converts the camera fields of the actors
// it knows (the field then holds 0x4000 + the TOD id); the others still hold TOD's plain id, and the camera runs as 0x4000 + that id. Either
// spelling matches, and a converted field is never offset twice.
inline bool CameraIs(int running, int named) { return running == named || (named >= 0 && named < 0x4000 && running == 0x4000 + named); }

// TOD's camera path ids are HOTD2's + 0x22 (every task compared: Todus.exe pushes 0x11F / 0x120 / 0x175 + 0x22 ... where HOTD2 pushes 0xFD / 0xFE /
// 0x175), and the imported paths sit under 0x4000 + the TOD id. The path end ticks (0x00576D38[path]) are the same numbers one id higher.
inline int PathKey(bool tod, int nativePath) { return tod ? 0x4000 + nativePath + 0x22 : nativePath; }

// The HOTD2 camera id a TOD running camera stands for in a task whose switch was written for HOTD2's ids; `map` pairs {TOD id, HOTD2 id}
// read off the matching jump tables of Todus.exe (tools/camdiff.py SWITCH lines). Other cameras are returned unchanged.
inline int NativeCam(int running, std::initializer_list<std::pair<int, int>> map) {
    if (running < 0x4000) return running;
    for (const auto& m : map)
        if (running - 0x4000 == m.first) return m.second;
    return running;
}

}  // namespace game
