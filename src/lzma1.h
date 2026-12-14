// Raw LZMA1 decoder (5 property bytes + stream, known output size), the form UnityFS uses.
// Follows the public-domain reference decoder description of the LZMA SDK (lzma-specification). Bounds-checked.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace skins::lzma {

struct Range {
    const uint8_t* p; size_t n, at = 0;
    uint32_t range = 0xFFFFFFFFu, code = 0;
    bool ok = true;
    uint8_t Byte() { if (at >= n) { ok = false; return 0; } return p[at++]; }
    void Init() { if (Byte() != 0) ok = false; for (int i = 0; i < 4; ++i) code = (code << 8) | Byte(); }
    void Normalize() { if (range < (1u << 24)) { range <<= 8; code = (code << 8) | Byte(); } }
    unsigned Bit(uint16_t& prob) {
        const uint32_t bound = (range >> 11) * prob;
        unsigned bit;
        if (code < bound) { prob = static_cast<uint16_t>(prob + ((2048 - prob) >> 5)); range = bound; bit = 0; }
        else { prob = static_cast<uint16_t>(prob - (prob >> 5)); code -= bound; range -= bound; bit = 1; }
        Normalize();
        return bit;
    }
    uint32_t Direct(int bits) {
        uint32_t r = 0;
        while (bits-- > 0) {
            range >>= 1;
            code -= range;
            const uint32_t t = 0u - (code >> 31);
            code += range & t;
            Normalize();
            r = (r << 1) + t + 1;
        }
        return r;
    }
    unsigned Tree(uint16_t* probs, int bits) {
        unsigned m = 1;
        for (int i = 0; i < bits; ++i) m = (m << 1) + Bit(probs[m]);
        return m - (1u << bits);
    }
    unsigned ReverseTree(uint16_t* probs, int bits) {
        unsigned m = 1, sym = 0;
        for (int i = 0; i < bits; ++i) { const unsigned b = Bit(probs[m]); m = (m << 1) + b; sym |= b << i; }
        return sym;
    }
};

struct LenCoder {
    uint16_t choice = 1024, choice2 = 1024, low[16][8], mid[16][8], high[256];
    LenCoder() { for (auto& a : low) for (auto& v : a) v = 1024; for (auto& a : mid) for (auto& v : a) v = 1024; for (auto& v : high) v = 1024; }
    unsigned Decode(Range& rc, unsigned posState) {
        if (!rc.Bit(choice)) return rc.Tree(low[posState], 3);
        if (!rc.Bit(choice2)) return 8 + rc.Tree(mid[posState], 3);
        return 16 + rc.Tree(high, 8);
    }
};

// src = 5 property bytes followed by the compressed stream. Fills dst[0..dstLen) completely or returns false.
inline bool Decode(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    if (srcLen < 10 || src[0] >= 9 * 5 * 5) return false;
    unsigned d = src[0];
    const unsigned lc = d % 9; d /= 9;
    const unsigned pb = d / 5, lp = d % 5;
    if (lc + lp > 12) return false;
    Range rc{src + 5, srcLen - 5};
    rc.Init();

    std::vector<uint16_t> lit(static_cast<size_t>(0x300) << (lc + lp), 1024);
    uint16_t isMatch[12][16], isRep[12], isRepG0[12], isRepG1[12], isRepG2[12], isRep0Long[12][16], posSlot[4][64], posDec[115], align[16];
    for (int s = 0; s < 12; ++s) {
        isRep[s] = isRepG0[s] = isRepG1[s] = isRepG2[s] = 1024;
        for (int k = 0; k < 16; ++k) isMatch[s][k] = isRep0Long[s][k] = 1024;
    }
    for (auto& a : posSlot) for (auto& v : a) v = 1024;
    for (auto& v : posDec) v = 1024;
    for (auto& v : align) v = 1024;
    LenCoder lenCoder, repLenCoder;

    size_t out = 0;
    uint32_t rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0;
    unsigned state = 0;
    while (out < dstLen) {
        if (!rc.ok) return false;
        const unsigned posState = static_cast<unsigned>(out) & ((1u << pb) - 1);
        if (!rc.Bit(isMatch[state][posState])) {
            const unsigned prev = out ? dst[out - 1] : 0;
            uint16_t* probs = &lit[0x300 * (((static_cast<unsigned>(out) & ((1u << lp) - 1)) << lc) + (prev >> (8 - lc)))];
            unsigned symbol = 1;
            if (state >= 7) {
                if (rep0 >= out) return false;
                unsigned match = dst[out - rep0 - 1];
                while (symbol < 0x100) {
                    const unsigned matchBit = (match >> 7) & 1;
                    match <<= 1;
                    const unsigned bit = rc.Bit(probs[((1 + matchBit) << 8) + symbol]);
                    symbol = (symbol << 1) | bit;
                    if (matchBit != bit) break;
                }
            }
            while (symbol < 0x100) symbol = (symbol << 1) | rc.Bit(probs[symbol]);
            dst[out++] = static_cast<uint8_t>(symbol - 0x100);
            state = state < 4 ? 0 : (state < 10 ? state - 3 : state - 6);
            continue;
        }
        unsigned len;
        if (rc.Bit(isRep[state])) {
            if (out == 0) return false;
            if (!rc.Bit(isRepG0[state])) {
                if (!rc.Bit(isRep0Long[state][posState])) {
                    if (rep0 >= out) return false;
                    state = state < 7 ? 9 : 11;
                    dst[out] = dst[out - rep0 - 1];
                    ++out;
                    continue;
                }
            } else {
                uint32_t dist;
                if (!rc.Bit(isRepG1[state])) dist = rep1;
                else {
                    if (!rc.Bit(isRepG2[state])) dist = rep2;
                    else { dist = rep3; rep3 = rep2; }
                    rep2 = rep1;
                }
                rep1 = rep0;
                rep0 = dist;
            }
            len = repLenCoder.Decode(rc, posState);
            state = state < 7 ? 8 : 11;
        } else {
            rep3 = rep2; rep2 = rep1; rep1 = rep0;
            len = lenCoder.Decode(rc, posState);
            state = state < 7 ? 7 : 10;
            const unsigned slot = rc.Tree(posSlot[len < 4 ? len : 3], 6);
            if (slot < 4) rep0 = slot;
            else {
                const int directBits = static_cast<int>(slot >> 1) - 1;
                rep0 = (2u | (slot & 1u)) << directBits;
                if (slot < 14) rep0 += rc.ReverseTree(posDec + rep0 - slot, directBits);
                else {
                    rep0 += rc.Direct(directBits - 4) << 4;
                    rep0 += rc.ReverseTree(align, 4);
                }
            }
            if (rep0 == 0xFFFFFFFFu) return false;    // end marker before the announced size
        }
        len += 2;
        if (rep0 >= out || len > dstLen - out) return false;
        for (unsigned k = 0; k < len; ++k, ++out) dst[out] = dst[out - rep0 - 1];
    }
    return rc.ok;
}

} // namespace skins::lzma
