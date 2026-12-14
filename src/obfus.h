// Compile-time string obfuscation. Defeats a plain `strings` / class-dump pass over the shipped dylib's
// rodata: the literal text in OBF(...) is XOR-encoded by the compiler, not stored as-is, and only exists as
// plaintext for the instant Decode() builds it on the stack.
//
// Two things, both required, make this actually keep the plaintext out of the binary:
//
// 1. OBF(lit) builds the encoded array in a `static constexpr` object. A C++ string literal has static
//    storage duration and is emitted into rodata as-is the moment anything keeps a runtime-visible reference
//    to it, REGARDLESS of optimization level -- so merely encoding it "at construction time" in an ordinary
//    (non-constexpr) local is not enough; the original literal still ends up sitting in the binary right next
//    to the encoded copy. A `static constexpr` object's initializer must be evaluated as a constant
//    expression by the compiler's front end, which consumes the literal during translation: the compiler
//    never needs to keep the original bytes addressable at runtime, only the already-encoded object.
// 2. Decode() is declared here but DEFINED in obfus.cpp, a separate translation unit with no definition
//    visible to the caller. Without that, an optimizer that can see both the (now constexpr, still knowable)
//    encode and the decode in the same translation unit can fold the whole round trip straight back to the
//    plaintext at -O1 and above and emit THAT into rodata instead. Crossing a real TU boundary (no LTO in
//    this project's build) stops that: the caller only sees a call to an external function over an opaque
//    byte array.
//
// This is NOT cryptography either way. A reverse engineer who finds Decode() (or just breakpoints it)
// recovers the string in full, same as any obfuscation scheme without a secret the attacker lacks. Use it
// only for values that are not already visible on screen or in a UI label (license endpoint, public key,
// Keychain service name, settings file names, the jailbreak/instrumentation evasion list): those gain
// nothing from this, since a screenshot or class-dump of the running UI shows them anyway regardless of how
// the binary stores the bytes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace obfus {
namespace detail {

// Per-byte key mixes the string's own length and position so two different OBF() calls in the same binary
// do not share one fixed repeating byte pattern that a scanner could key on.
inline constexpr uint8_t KeyByte(size_t i, size_t len) {
    return static_cast<uint8_t>(0xA5 ^ ((i * 0x2F + len * 0x9D + 0x37) & 0xFF));
}

} // namespace detail

template <size_t N>
struct Obfuscated {
    uint8_t data[N];   // N includes the literal's trailing NUL
    constexpr explicit Obfuscated(const char (&s)[N]) : data{} {
        for (size_t i = 0; i < N; ++i) data[i] = static_cast<uint8_t>(s[i]) ^ detail::KeyByte(i, N);
    }
};

// Defined in obfus.cpp. `n` is sizeof(the original literal), including its NUL; the returned string excludes it.
std::string Decode(const uint8_t* data, size_t n);

} // namespace obfus

// The immediately-invoked lambda gives the `static constexpr` object its own scope per call site (two OBF()
// calls in the same function would otherwise redeclare the same name). `_o` must be a compile-time constant:
// if a future edit makes `lit` not a compile-time string literal, this fails to compile instead of silently
// falling back to a runtime (and therefore binary-visible) encode.
#define OBF(lit) ([]() -> std::string { \
        static constexpr ::obfus::Obfuscated<sizeof(lit)> _o(lit); \
        return ::obfus::Decode(_o.data, sizeof(lit)); \
    }())
