// Known SHA-256 vectors for the installer's hash (src/setup/sha256.h).
#include <cstdio>
#include <string>

#include "setup/sha256.h"

static std::string Hash(const std::string& s) {
    setup::Sha256 h;
    h.Update(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    return h.Hex();
}

int main() {
    int fails = 0;
    const auto check = [&](const std::string& got, const char* want) { if (got != want) { std::fprintf(stderr, "FAIL %s != %s\n", got.c_str(), want); ++fails; } };
    check(Hash(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check(Hash("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    check(Hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    check(Hash(std::string(1000000, 'a')), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    if (!fails) std::puts("setup_sha256_test OK");
    return fails ? 1 : 0;
}
