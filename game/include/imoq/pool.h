#ifndef IMOQ_POOL_H
#define IMOQ_POOL_H

#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

namespace imoq {

// Pointers stay valid as the pool grows.
template <class T> class BlockPool {
public:
    explicit BlockPool(int blockSize)
        : blockSize_(blockSize)
    {
        if (blockSize <= 0) {
            std::abort();
        }
    }

    void Release()
    {
        decltype(blocks_)().swap(blocks_);
    }

    BlockPool(const BlockPool&) = delete;
    BlockPool& operator=(const BlockPool&) = delete;

    T& operator[](size_t index)
    {
        if (index >= SIZE_MAX / sizeof(T)) {
            std::abort();
        }
        Reserve(index + 1);
        return blocks_[index / blockSize_][index % blockSize_];
    }

    size_t size() const
    {
        return blocks_.size() * blockSize_;
    }

    bool Contains(const T* p) const
    {
        std::less<const T*> less;
        for (const auto& block : blocks_) {
            if (!less(p, block.get()) && less(p, block.get() + blockSize_)) {
                return true;
            }
        }
        return false;
    }

    T* Grow()
    {
        blocks_.push_back(std::make_unique<T[]>(blockSize_));
        return blocks_.back().get();
    }

    void Reserve(size_t count)
    {
        while (size() < count) {
            Grow();
        }
    }

private:
    size_t blockSize_;
    std::vector<std::unique_ptr<T[]>> blocks_;
};

template <class T> class PoolView {
public:
    PoolView() = default;
    PoolView(BlockPool<T>& pool)
        : pool_(&pool)
    {
    }

    T& operator[](size_t index)
    {
        return (*pool_)[index];
    }

    size_t size() const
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

private:
    BlockPool<T>* pool_ = nullptr;
};

} // namespace imoq

#endif
