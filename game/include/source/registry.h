#ifndef IMOQ_REGISTRY_H
#define IMOQ_REGISTRY_H

#include <cstddef>

namespace imoq {

template <class Word, std::size_t N> constexpr bool BitTest(const Word (&words)[N], int bit) noexcept
{
    constexpr int kBits = static_cast<int>(sizeof(Word) * 8);
    if (bit < 0) {
        return false;
    }
    const std::size_t wordIndex = static_cast<std::size_t>(bit / kBits);
    if (wordIndex >= N) {
        return false;
    }
    return (words[wordIndex] & (static_cast<Word>(1) << (bit % kBits))) != 0;
}

template <class Word, std::size_t N> constexpr void BitSet(Word (&words)[N], int bit) noexcept
{
    constexpr int kBits = static_cast<int>(sizeof(Word) * 8);
    if (bit < 0) {
        return;
    }
    const std::size_t wordIndex = static_cast<std::size_t>(bit / kBits);
    if (wordIndex < N) {
        words[wordIndex] |= (static_cast<Word>(1) << (bit % kBits));
    }
}

template <class Word, std::size_t N> constexpr void BitClear(Word (&words)[N], int bit) noexcept
{
    constexpr int kBits = static_cast<int>(sizeof(Word) * 8);
    if (bit < 0) {
        return;
    }
    const std::size_t wordIndex = static_cast<std::size_t>(bit / kBits);
    if (wordIndex < N) {
        words[wordIndex] &= ~(static_cast<Word>(1) << (bit % kBits));
    }
}

} // namespace imoq

#endif
