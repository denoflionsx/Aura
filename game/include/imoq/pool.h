#ifndef IMOQ_POOL_H
#define IMOQ_POOL_H

#include "imoq/vector.h"

namespace imoq {

// Object pool that grows in fixed blocks. Elements never move, so callers can keep
// pointers to them; new blocks are value-initialized (zeroed for plain structs).
template <class T> class BlockPool {
public:
    explicit BlockPool(int blockSize)
        : blockSize_(blockSize)
    {
    }

    ~BlockPool()
    {
        Release();
    }

    // Frees every block; the pool starts empty again
    void Release()
    {
        for (T* block : blocks_) {
            delete[] block;
        }
        blocks_ = Vector<T*>();
    }

    BlockPool(const BlockPool&) = delete;
    BlockPool& operator=(const BlockPool&) = delete;

    T& operator[](int i)
    {
        Reserve(i + 1);
        return blocks_[i / blockSize_][i % blockSize_];
    }

    unsigned int size() const
    {
        return blocks_.size() * blockSize_;
    }

    int BlockSize() const
    {
        return blockSize_;
    }

    // Whether p is one of the pool's elements
    bool Contains(const T* p) const
    {
        for (const T* block : blocks_) {
            if (p >= block && p < block + blockSize_) {
                return true;
            }
        }
        return false;
    }

    // Adds a block and returns its first element.
    T* Grow()
    {
        const int first = size();
        blocks_.push_back(new T[blockSize_]());
        return &(*this)[first];
    }

    // Ensures at least `count` elements exist.
    void Reserve(int count)
    {
        while (static_cast<int>(size()) < count) {
            blocks_.push_back(new T[blockSize_]());
        }
    }

private:
    int blockSize_;
    Vector<T*> blocks_;
};

// Rebindable handle to a BlockPool, for owners that switch between pools.
template <class T> class PoolView {
public:
    PoolView() = default;
    PoolView(BlockPool<T>& pool)
        : pool_(&pool)
    {
    }

    T& operator[](int i)
    {
        return (*pool_)[i];
    }

    unsigned int size() const
    {
        return pool_ ? pool_->size() : 0;
    }

    T* Grow()
    {
        return pool_->Grow();
    }

    bool Contains(const T* p) const
    {
        return pool_ && pool_->Contains(p);
    }

    int BlockSize() const
    {
        return pool_->BlockSize();
    }

private:
    BlockPool<T>* pool_ = nullptr;
};

} // namespace imoq

#endif
