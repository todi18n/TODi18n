#pragma once
// Keychron C3 Pro 8K (ISO, USB 3434:0531) key lights straight from the game, on Windows (SetupAPI + hid.dll) and Linux (hidraw): the same
// job as tools/keychron_leds.py, without Python or a second process. Takes the lines of the key light stream (led_sink.h: "K <index>:<level> ..." / "-") and writes the colours of
// the keys over the keyboard's Raw HID interface (usage page 0xFF60; openable by any user on Windows, on Linux through the udev rule of docs/KEYCHRON-LEDS.md) with Keychron's per-key colour command
// (0xA8 0x0A). RAM only, never the save command; the colours the keyboard had (and its own effect) are put back when the keys stop
// glowing and when this object is destroyed. All keyboard traffic runs on a worker thread, the game thread only hands over the newest line.
// Android: the USB host API of TodActivity (keychronOpen / keychronXfer, android/), reached over JNI; the connection (and the permission dialog) is
// handled on the worker thread, which retries until the keyboard is there. Details and the protocol: docs/KEYCHRON-LEDS.md.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>

extern "C" {
#include <hidsdi.h>
}
#else
#ifdef __ANDROID__
#include <jni.h>
#include <SDL3/SDL_system.h>
#endif
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace port {

class KeychronHid {
public:
    ~KeychronHid() {
        if (thread_.joinable()) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                quit_ = true;
            }
            cv_.notify_one();
            thread_.join();
        }
#ifdef _WIN32
        if (dev_ != INVALID_HANDLE_VALUE) CloseHandle(dev_);
        if (event_) CloseHandle(event_);
#else
        if (fd_ >= 0) close(fd_);
#endif
    }

    // False when no such keyboard is plugged in or it does not answer Keychron's per-key colour command (other firmware).
    bool Open() {
#ifdef __ANDROID__
        thread_ = std::thread([this] { Run(); });   // connects (and waits for the USB permission) on the worker thread
        return true;
#endif
        if (!FindAndOpen()) return false;
#ifdef _WIN32
        event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event_) return false;
#endif
        if (!ReadAll()) return false;
        shown_ = base_;
        effectBase_ = effect_ = GetEffect();
        thread_ = std::thread([this] { Run(); });
        return true;
    }

    // One line of the key light stream; only the newest one matters.
    void Set(const std::string& line) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_ = line;
            has_ = true;
        }
        cv_.notify_one();
    }

private:
    using Colour = std::array<uint8_t, 3>;   // H, S, V
    static constexpr int kLeds = 100, kPerKeyEffect = 23, kOnLevel = 90;
    static constexpr Colour kRed{0, 255, 255}, kWhite{0, 0, 255};
    // The game's key table (index = position on a US keyboard) -> LED of the C3 Pro 8K ISO; -1: not identified, lights nothing.
    static constexpr int kLed[54] = {26, 17, 18, 19, 20, 21, 22, 23, 24, 25, 51, 69, 16, 62, 67, 72, 53, 36, 28, 54, 55, 56, 27, 41, 57, 58, 44, 45, 59, 71,
                                     70, 42, 43, 73, 34, 37, 52, 74, 38, 40, 68, 35, 66, 39, 65, 60, 61, -1, -1, -1, 46, 63, 75, 64};

#ifdef _WIN32
    bool FindAndOpen() {
        GUID guid;
        HidD_GetHidGuid(&guid);
        HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (set == INVALID_HANDLE_VALUE) return false;
        bool found = false;
        for (DWORD i = 0; !found; ++i) {
            SP_DEVICE_INTERFACE_DATA ifc{};
            ifc.cbSize = sizeof(ifc);
            if (!SetupDiEnumDeviceInterfaces(set, nullptr, &guid, i, &ifc)) break;
            DWORD size = 0;
            SetupDiGetDeviceInterfaceDetailW(set, &ifc, nullptr, 0, &size, nullptr);
            if (size == 0) continue;
            std::vector<char> buf(size);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(set, &ifc, detail, size, nullptr, nullptr)) continue;
            // Access 0: enough to read the attributes of a device whose collection (a keyboard) is protected.
            HANDLE probe = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (probe == INVALID_HANDLE_VALUE) continue;
            HIDD_ATTRIBUTES attr{};
            attr.Size = sizeof(attr);
            bool match = HidD_GetAttributes(probe, &attr) && attr.VendorID == 0x3434 && attr.ProductID == 0x0531;
            if (match) {
                PHIDP_PREPARSED_DATA pp = nullptr;
                HIDP_CAPS caps{};
                match = HidD_GetPreparsedData(probe, &pp);
                if (match) {
                    match = HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == 0xFF60 && caps.OutputReportByteLength == 33 &&
                            caps.InputReportByteLength == 33;
                    HidD_FreePreparsedData(pp);
                }
            }
            CloseHandle(probe);
            if (!match) continue;
            dev_ = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED, nullptr);
            found = dev_ != INVALID_HANDLE_VALUE;
        }
        SetupDiDestroyDeviceInfoList(set);
        return found;
    }

#elif defined(__ANDROID__)
    // TodActivity.keychronOpen(): finds the keyboard, asks for the USB permission once, claims the Raw HID interface; false until all that is done.
    bool FindAndOpen() { return CallActivity("keychronOpen", "()Z", nullptr) == 1; }

    // Calls a method of the activity (TodActivity) from the worker thread. Returns 1 / 0 for a boolean method; for "([B)[B" the answer is in `answer`.
    int CallActivity(const char* name, const char* signature, const std::vector<uint8_t>* request, std::vector<uint8_t>* answer = nullptr) {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        if (!env || !activity) return -1;
        int result = 0;
        jclass cls = env->GetObjectClass(activity);
        jmethodID method = cls ? env->GetMethodID(cls, name, signature) : nullptr;
        if (method) {
            if (request) {
                jbyteArray in = env->NewByteArray(jsize(request->size()));
                env->SetByteArrayRegion(in, 0, jsize(request->size()), reinterpret_cast<const jbyte*>(request->data()));
                jbyteArray out = static_cast<jbyteArray>(env->CallObjectMethod(activity, method, in));
                if (out && answer) {
                    answer->resize(size_t(env->GetArrayLength(out)));
                    env->GetByteArrayRegion(out, 0, jsize(answer->size()), reinterpret_cast<jbyte*>(answer->data()));
                    result = 1;
                }
                if (out) env->DeleteLocalRef(out);
                env->DeleteLocalRef(in);
            } else {
                result = env->CallBooleanMethod(activity, method) ? 1 : 0;
            }
        }
        if (env->ExceptionCheck()) { env->ExceptionClear(); result = 0; }
        if (cls) env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return result;
    }
#else
    // The Raw HID interface (interface 1) of USB 3434:0531 among /dev/hidraw*; needs the udev rule of docs/KEYCHRON-LEDS.md (open read/write).
    bool FindAndOpen() {
        namespace fs = std::filesystem;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator("/sys/class/hidraw", ec)) {
            const fs::path dev = e.path() / "device";
            std::ifstream uevent(dev / "uevent");
            std::stringstream text;
            text << uevent.rdbuf();
            if (text.str().find("HID_ID=0003:00003434:00000531") == std::string::npos) continue;
            std::ifstream number(fs::weakly_canonical(dev, ec) / ".." / "bInterfaceNumber");
            std::string n;
            number >> n;
            if (n != "01") continue;
            fd_ = open(("/dev/" + e.path().filename().string()).c_str(), O_RDWR | O_CLOEXEC);
            if (fd_ >= 0) return true;
        }
        return false;
    }
#endif

    // Sends one 32-byte command and returns the 32-byte answer ({} on timeout).
    std::vector<uint8_t> Query(std::initializer_list<uint8_t> bytes) {
        uint8_t cmd[32] = {0};
        std::copy(bytes.begin(), bytes.end(), cmd);
        return Query(cmd, sizeof(cmd));
    }
#ifdef _WIN32
    std::vector<uint8_t> Query(const uint8_t* cmd, size_t size) {
        uint8_t out[33] = {0};   // report id 0, then 32 payload bytes
        std::copy(cmd, cmd + size, out + 1);
        OVERLAPPED ov{};
        ov.hEvent = event_;
        ResetEvent(event_);
        DWORD done = 0;
        if (!WriteFile(dev_, out, sizeof(out), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING) return {};
        if (WaitForSingleObject(event_, 1000) != WAIT_OBJECT_0) { CancelIo(dev_); return {}; }
        if (!GetOverlappedResult(dev_, &ov, &done, FALSE)) return {};
        uint8_t in[33] = {0};
        ov = {};
        ov.hEvent = event_;
        ResetEvent(event_);
        if (!ReadFile(dev_, in, sizeof(in), nullptr, &ov) && GetLastError() != ERROR_IO_PENDING) return {};
        if (WaitForSingleObject(event_, 1000) != WAIT_OBJECT_0) { CancelIo(dev_); return {}; }
        if (!GetOverlappedResult(dev_, &ov, &done, FALSE) || done < 33) return {};
        return std::vector<uint8_t>(in + 1, in + 33);   // drop the report id
    }
#elif defined(__ANDROID__)
    std::vector<uint8_t> Query(const uint8_t* cmd, size_t size) {
        std::vector<uint8_t> out(32, 0), in;   // no report id, 32 payload bytes (as hidraw)
        std::copy(cmd, cmd + size, out.begin());
        return CallActivity("keychronXfer", "([B)[B", &out, &in) == 1 && in.size() == 32 ? in : std::vector<uint8_t>{};
    }
#else
    std::vector<uint8_t> Query(const uint8_t* cmd, size_t size) {
        uint8_t out[32] = {0};   // hidraw: no report id, 32 payload bytes
        std::copy(cmd, cmd + size, out);
        if (write(fd_, out, sizeof(out)) != ssize_t(sizeof(out))) return {};
        pollfd p{fd_, POLLIN, 0};
        if (poll(&p, 1, 1000) <= 0) return {};
        uint8_t in[32] = {0};
        return read(fd_, in, sizeof(in)) == ssize_t(sizeof(in)) ? std::vector<uint8_t>(in, in + 32) : std::vector<uint8_t>{};
    }
#endif

    int GetEffect() {
        const auto r = Query({0x08, 3, 2});   // VIA get value: RGB matrix channel, effect
        return !r.empty() && r[0] == 0x08 ? r[3] : -1;
    }

    // The colours only show in the per-key effect: switch to it while keys glow and back to the keyboard's own effect after (RAM only).
    void UseEffect(bool perKey) {
        const int want = perKey ? kPerKeyEffect : effectBase_;
        if (want >= 0 && want != effect_) {
            Query({0x07, 3, 2, uint8_t(want)});
            effect_ = want;
        }
    }

    bool ReadAll() {
        base_.clear();
        for (int s = 0; s < kLeds; s += 9) {
            const int n = std::min(9, kLeds - s);
            const auto r = Query({0xA8, 0x09, uint8_t(s), uint8_t(n)});
            if (r.empty() || r[0] != 0xA8) return false;
            for (int i = 0; i < n; ++i) base_.push_back({r[3 + i * 3], r[4 + i * 3], r[5 + i * 3]});
        }
        return true;
    }

    // Only the 9-LED chunks that differ from what the keyboard shows are sent.
    void Show(const std::vector<Colour>& state) {
        for (int s = 0; s < kLeds; s += 9) {
            const int n = std::min(9, kLeds - s);
            if (std::equal(state.begin() + s, state.begin() + s + n, shown_.begin() + s)) continue;
            uint8_t cmd[32] = {0xA8, 0x0A, uint8_t(s), uint8_t(n)};
            for (int i = 0; i < n; ++i) for (int c = 0; c < 3; ++c) cmd[4 + i * 3 + c] = state[s + i][c];
            Query(cmd, sizeof(cmd));
            std::copy(state.begin() + s, state.begin() + s + n, shown_.begin() + s);
        }
    }

    // "K 12:105 50:75" -> colours of all LEDs; "-" -> empty (the tutorial / round keyboard is not running).
    static std::vector<Colour> LitState(const std::string& line) {
        if (line.empty() || line[0] != 'K') return {};
        std::vector<Colour> state(kLeds, kWhite);
        size_t p = 1;
        while (p < line.size()) {
            while (p < line.size() && line[p] == ' ') ++p;
            const size_t end = line.find(' ', p);
            const std::string item = line.substr(p, end == std::string::npos ? std::string::npos : end - p);
            p = end == std::string::npos ? line.size() : end;
            const size_t colon = item.find(':');
            if (colon == std::string::npos) continue;
            const int index = atoi(item.c_str()), level = atoi(item.c_str() + colon + 1);
            if (index >= 0 && index < 54 && kLed[index] >= 0 && level >= kOnLevel) state[size_t(kLed[index])] = kRed;
        }
        return state;
    }

    void Restore() {
        Show(base_);
        UseEffect(false);
    }

#ifdef __ANDROID__
    // Waits for the keyboard (plugged in, permission given), then reads its colours and effect as Open() does on the other systems.
    bool Connect() {
        for (;;) {
            if (FindAndOpen() && ReadAll()) {
                shown_ = base_;
                effectBase_ = effect_ = GetEffect();
                return true;
            }
            std::unique_lock<std::mutex> lock(mutex_);
            if (cv_.wait_for(lock, std::chrono::seconds(2), [this] { return quit_; })) return false;
        }
    }
#endif

    void Run() {
#ifdef __ANDROID__
        if (!Connect()) return;
#endif
        for (;;) {
            std::string line;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return has_ || quit_; });
                if (quit_) break;
                line = pending_;
                has_ = false;
            }
            const auto state = LitState(line);
            if (!state.empty()) {
                UseEffect(true);
                Show(state);
            } else {
                Show(base_);
                UseEffect(false);
            }
        }
        Restore();
    }

#ifdef _WIN32
    HANDLE dev_ = INVALID_HANDLE_VALUE;
    HANDLE event_ = nullptr;
#else
    int fd_ = -1;
#endif
    std::vector<Colour> base_, shown_;
    int effect_ = -1, effectBase_ = -1;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::string pending_;
    bool has_ = false, quit_ = false;
};

}  // namespace port
