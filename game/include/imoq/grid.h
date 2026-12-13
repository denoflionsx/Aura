#ifndef IMOQ_GRID_H
#define IMOQ_GRID_H

#include <cstdlib>
#include <vector>

namespace imoq {

// Wrap array cells to keep the alignment of VU vectors.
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
        if (width < 0 || height < 0 || (height && static_cast<size_t>(width) > cells_.max_size() / height)) {
            std::abort();
        }
        width_ = width;
        height_ = height;
        cells_.clear();
        cells_.resize(static_cast<size_t>(width) * height);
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
        return &cells_[static_cast<size_t>(x) * height_].value;
    }

    const T* operator[](int x) const
    {
        return &cells_[static_cast<size_t>(x) * height_].value;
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
    std::vector<Cell> cells_;
    int width_ = 0;
    int height_ = 0;
};

} // namespace imoq

#endif
