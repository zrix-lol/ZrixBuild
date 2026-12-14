// Decode() for src/obfus.h. Kept in its own translation unit on purpose: see the comment in obfus.h for why
// (a header-only decode lets the optimizer fold the whole encode/decode chain back to the plaintext literal).
#include "obfus.h"

namespace obfus {

std::string Decode(const uint8_t* data, size_t n) {
    if (!data || n == 0) return std::string();
    std::string out(n - 1, '\0');
    for (size_t i = 0; i < n - 1; ++i) out[i] = static_cast<char>(data[i] ^ detail::KeyByte(i, n));
    return out;
}

} // namespace obfus
