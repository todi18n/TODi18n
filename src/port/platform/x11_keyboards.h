#pragma once
// Which physical keyboard a key press came from, on an X11 session. SDL's X11 backend reports every keyboard as id 0
// (its XInput2 key events are compiled out: they only reach the window under the mouse), so the typing mode's two-player
// setup could never tell the keyboards apart. XInput2 *raw* key events carry the slave device (`sourceid`) and are delivered to
// any client on the root window whatever has the focus; this class listens on a connection of its own and lets the platform
// layer attach the id to SDL's key events by their platform key code.
#include <cstdint>
#include <deque>
#include <map>
#include <string>

struct _XDisplay;

namespace platform {

class X11Keyboards {
public:
    X11Keyboards();
    ~X11Keyboards();
    X11Keyboards(const X11Keyboards&) = delete;
    X11Keyboards& operator=(const X11Keyboards&) = delete;

    bool Ok() const { return display_ != nullptr; }
    // The slave keyboard that produced the most recent press (down) or release of X key code `keycode`; auto-repeats carry no
    // raw event, so they get the keyboard of the key's last event. 0 when nothing is known.
    uint32_t Lookup(int keycode, bool down);
    std::string Name(uint32_t id) const;
    int Count() const { return int(names_.size()); }

private:
    void Drain();
    struct Event { uint32_t id; int code; bool down; };
    _XDisplay* display_ = nullptr;
    int opcode_ = 0;
    std::deque<Event> queue_;
    std::map<uint32_t, std::string> names_;  // the physical keyboards (XInput2 slave keyboards, minus the XTEST one)
    std::map<int, uint32_t> last_;           // key code -> the keyboard of its last event
};

}  // namespace platform
