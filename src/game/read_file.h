#pragma once
// Reads the rest of a stream in one call. std::istreambuf_iterator goes through the stream buffer one character at a time: on
// WebAssembly that was 40 % of a scene change (about 50 ms of 125; docs/WASM-PORT.md section 16), and it is slower than needed natively too.
#include <cstdint>
#include <istream>
#include <iterator>
#include <vector>

namespace game {

inline std::vector<uint8_t> ReadRest(std::istream& in) {
    std::vector<uint8_t> out;
    const std::streampos here = in.tellg();
    if (here != std::streampos(-1)) {
        in.seekg(0, std::ios::end);
        const std::streampos end = in.tellg();
        in.seekg(here);
        if (end != std::streampos(-1) && end >= here) {
            out.resize(static_cast<size_t>(end - here));
            in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
            out.resize(static_cast<size_t>(in.gcount()));
            return out;
        }
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());   // a stream that cannot seek
    return out;
}

}  // namespace game
