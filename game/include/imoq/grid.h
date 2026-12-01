#ifndef IMOQ_GRID_H
#define IMOQ_GRID_H

#include "imoq/vector.h"

namespace imoq {

// Two-dimensional array sized at runtime, stored column-major so `grid[x][y]` indexes like the
// fixed `T[w][h]` arrays it replaces. Cells are value-initialized when the grid is resized.
// T may be an array type such as sceVu0FVECTOR; pass its alignment as Align, since attributes on
// a typedef (aligned(16) on VU0 vectors) are dropped when it is used as a template argument.
template <class T, unsigned int Align = alignof(T)> class Grid {
    struct alignas(Align) Cell {
        T value;
    };
    static_assert(sizeof(Cell) == sizeof(T));

public:
    Grid() = default;

    Grid(int width, int height)
    {
        Resize(width, height);
    }

    void Resize(int width, int height)
    {
        width_ = width;
        height_ = height;
        cells_.clear();
        cells_.resize(width * height);
    }

    int Width() const
    {
        return width_;
    }

    int Height() const
    {
        return height_;
    }

    // Column x; index it with y
    T* operator[](int x)
    {
        return &cells_[x * height_].value;
    }

    const T* operator[](int x) const
    {
        return &cells_[x * height_].value;
    }

    bool Contains(int x, int y) const
    {
        return x >= 0 && y >= 0 && x < width_ && y < height_;
    }

    void Fill(const T& value)
    {
        for (Cell& cell : cells_) {
            cell.value = value;
        }
    }

private:
    Vector<Cell> cells_;
    int width_ = 0;
    int height_ = 0;
};

} // namespace imoq

#endif
