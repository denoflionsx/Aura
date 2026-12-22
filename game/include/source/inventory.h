#ifndef INVENTORY_H
#define INVENTORY_H

#include <algorithm>
#include <iterator>
#include <limits>
#include <span>

class ccItemList {
public:
    /* 0x00 */ signed short id;
    /* 0x02 */ char category;
    /* 0x03 */ char num;
}; /* size 0x4 */

// Both character bags and shared storage use the same display order and stack limit.
inline bool ccAddInventoryItem(std::span<ccItemList> items, int category, int id, int quantity)
{
    constexpr int displayOrder[] = { 10, 13, 11, 12, 14, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    // Saves can be updated while the gameplay overlay containing the catalogs is unloaded.
    if (category < 0 || static_cast<unsigned int>(category) >= std::size(displayOrder) || id < 0 || id > std::numeric_limits<short>::max()) {
        return false;
    }
    auto slot = items.end();
    for (auto it = items.begin(); it != items.end(); ++it) {
        if ((it->id == id && it->category == category) || (slot == items.end() && it->id < 0)) {
            slot = it;
        }
    }
    if (slot == items.end()) {
        return false;
    }
    const int count = slot->id < 0 ? 0 : slot->num;
    const int added = std::clamp(quantity, -count, 99 - count);
    *slot = { static_cast<short>(id), static_cast<char>(category), static_cast<char>(count + added) };

    const auto rank = [&](const ccItemList& item) { return std::find(std::begin(displayOrder), std::end(displayOrder), item.category); };
    std::sort(items.begin(), items.end(), [&](const auto& left, const auto& right) {
        if ((left.id < 0) != (right.id < 0)) {
            return right.id < 0;
        }
        const auto leftRank = rank(left);
        const auto rightRank = rank(right);
        return leftRank == rightRank ? left.id < right.id : leftRank < rightRank;
    });
    return added > 0;
}

#endif
