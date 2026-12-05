#include "platform/x11_keyboards.h"

#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>

#include <cstring>
#include <utility>

namespace platform {

X11Keyboards::X11Keyboards() {
    Display* display = XOpenDisplay(nullptr);
    if (!display) return;
    int event = 0, error = 0, major = 2, minor = 0;
    if (!XQueryExtension(display, "XInputExtension", &opcode_, &event, &error) || XIQueryVersion(display, &major, &minor) != Success) {
        XCloseDisplay(display);
        return;
    }
    unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {};
    XISetMask(mask, XI_RawKeyPress);
    XISetMask(mask, XI_RawKeyRelease);
    XIEventMask select;
    select.deviceid = XIAllMasterDevices;
    select.mask_len = sizeof(mask);
    select.mask = mask;
    XISelectEvents(display, DefaultRootWindow(display), &select, 1);
    int count = 0;
    if (XIDeviceInfo* devices = XIQueryDevice(display, XIAllDevices, &count)) {
        for (int i = 0; i < count; ++i)
            if (devices[i].use == XISlaveKeyboard && devices[i].name && !std::strstr(devices[i].name, "XTEST"))
                names_[uint32_t(devices[i].deviceid)] = devices[i].name;
        XIFreeDeviceInfo(devices);
    }
    XSync(display, False);
    display_ = display;
}

X11Keyboards::~X11Keyboards() {
    if (display_) XCloseDisplay(display_);
}

void X11Keyboards::Drain() {
    while (XPending(display_)) {
        XEvent event;
        XNextEvent(display_, &event);
        if (event.xcookie.type != GenericEvent || event.xcookie.extension != opcode_ || !XGetEventData(display_, &event.xcookie)) continue;
        if (event.xcookie.evtype == XI_RawKeyPress || event.xcookie.evtype == XI_RawKeyRelease) {
            const auto* raw = static_cast<const XIRawEvent*>(event.xcookie.data);
            const bool down = event.xcookie.evtype == XI_RawKeyPress;
            queue_.push_back({uint32_t(raw->sourceid), raw->detail, down});
            if (queue_.size() > 256) queue_.pop_front();
        }
        XFreeEventData(display_, &event.xcookie);
    }
}

uint32_t X11Keyboards::Lookup(int keycode, bool down) {
    if (!display_) return 0;
    XSync(display_, False);  // everything the server sent for this key is in our socket now
    Drain();
    // Raw events are global: keys pressed in other windows leave entries nobody asks for. The press SDL reports just now is the
    // newest one of its key code; it and every older entry of that key are used up.
    for (size_t i = queue_.size(); i-- > 0;) {
        if (queue_[i].code != keycode || queue_[i].down != down) continue;
        const uint32_t id = queue_[i].id;
        std::deque<Event> rest;  // the match and everything older of this key is used up
        for (size_t k = 0; k < queue_.size(); ++k)
            if (k > i || queue_[k].code != keycode || queue_[k].down != down) rest.push_back(queue_[k]);
        queue_ = std::move(rest);
        last_[keycode] = id;
        return id;
    }
    const auto known = last_.find(keycode);
    return known == last_.end() ? 0 : known->second;
}

std::string X11Keyboards::Name(uint32_t id) const {
    const auto found = names_.find(id);
    return found == names_.end() ? std::string() : found->second;
}

}  // namespace platform
