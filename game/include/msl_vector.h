// Partial MSL vector; pointer vectors share __vector_pod<unsigned int>
#ifndef MSL_VECTOR_H
#define MSL_VECTOR_H

#ifdef PC_PORT
// PC ports: MSL's vector stores every element as a 4-byte word, too small for 64-bit
// pointers. This keeps its interface (raw-pointer begin, end and insert) with real elements.
#include <stdlib.h> // the host's: "stdlib.h" would find the MSL copy beside this header

namespace std {

template <class T> class vector {
public:
    vector()
        : capacity_(0)
        , size_(0)
        , data_(0)
    {
    }
    ~vector()
    {
        if (data_) {
            ::operator delete(data_);
        }
    }
    T* begin()
    {
        return data_;
    }
    T* end()
    {
        return data_ + size_;
    }
    unsigned int size() const
    {
        return size_;
    }
    T& operator[](unsigned int n)
    {
        return data_[n];
    }
    T& at(unsigned int n)
    {
        if (n >= size_) {
            abort();
        }
        return data_[n];
    }
    void push_back(const T& x)
    {
        insert(end(), 1, x);
    }
    T* insert(T* position, const T& x)
    {
        unsigned int offset = position - data_;

        insert(position, 1, x);
        return data_ + offset;
    }
    void insert(T* position, unsigned int n, const T& x)
    {
        unsigned int pos = position - data_;
        T value = x; // x may refer to an element that moves
        unsigned int i;

        if (n == 0) {
            return;
        }
        if (size_ + n > capacity_) {
            unsigned int newcap = capacity_ ? capacity_ : 1;
            T* newdata;

            while (newcap < size_ + n) {
                newcap *= 2;
            }
            newdata = (T*)::operator new(newcap * sizeof(T));
            for (i = 0; i < pos; i++) {
                newdata[i] = data_[i];
            }
            for (i = pos; i < size_; i++) {
                newdata[i + n] = data_[i];
            }
            if (data_) {
                ::operator delete(data_);
            }
            data_ = newdata;
            capacity_ = newcap;
        }
        else {
            for (i = size_; i > pos; i--) {
                data_[i - 1 + n] = data_[i - 1];
            }
        }
        for (i = 0; i < n; i++) {
            data_[pos + i] = value;
        }
        size_ += n;
    }

private:
    unsigned int capacity_;
    unsigned int size_;
    T* data_;
};

}
#else
#include "msl_config.h"
#ifndef _MSL_NO_EXCEPTIONS
#include "msl/stdexcept"
#endif

namespace Metrowerks {
template <bool> class compile_assert;
template <> class compile_assert<true> { };

// The empty T1 is a base, so it takes no space
template <class T1, class T2> class compressed_pair_imp : private T1 {
public:
    /* 0x0 */ T2 second_;

    compressed_pair_imp(T2 y)
        : second_(y)
    {
    }

    T2& second()
    {
        return second_;
    }
}; /* size 0x4 */

template <class T1, class T2> class compressed_pair : private compressed_pair_imp<T1, T2> {
public:
    compressed_pair(T2 y)
        : compressed_pair_imp<T1, T2>(y)
    {
    }

    T2& second()
    {
        return compressed_pair_imp<T1, T2>::second();
    }
}; /* size 0x4 */
}

namespace std {
template <class T> class allocator { };

template <class T, class Allocator> class __vector_pod {
public:
    /* 0x0 */ Metrowerks::compressed_pair<Allocator, unsigned int> capacity_;
    /* 0x4 */ unsigned int size_;
    /* 0x8 */ T* data_;

    __vector_pod()
        : capacity_(0)
        , size_(0)
        , data_(0)
    {
    }

    ~__vector_pod()
    {
        if (data_) {
            ::operator delete(data_);
        }
    }

    T*& begin()
    {
        return data_;
    }

    T* end()
    {
        return begin() + size();
    }

    unsigned int size() const
    {
        return size_;
    }

    T& operator[](unsigned int n)
    {
        return data_[n];
    }

    T& at(unsigned int n);
    void insert(T* position, unsigned int n, const T& x);
}; /* size 0xc */

template <class T, class Allocator> T& __vector_pod<T, Allocator>::at(unsigned int n)
{
    if (n >= size_)
#ifndef _MSL_NO_EXCEPTIONS
        throw out_of_range("vector::at index out of range");
#else
        __msl_error("vector::at index out of range");
#endif
    return *(data_ + n);
}

template <class T>
class __vector_imp : private __vector_pod<unsigned int, allocator<unsigned int> >, private Metrowerks::compile_assert<sizeof(T) == sizeof(unsigned int)> {
public:
    using __vector_pod<unsigned int, allocator<unsigned int> >::size_;
    using __vector_pod<unsigned int, allocator<unsigned int> >::begin;
    using __vector_pod<unsigned int, allocator<unsigned int> >::end;
    using __vector_pod<unsigned int, allocator<unsigned int> >::operator[];
    using __vector_pod<unsigned int, allocator<unsigned int> >::at;
    using __vector_pod<unsigned int, allocator<unsigned int> >::insert;

    ~__vector_imp()
    {
    }
}; /* size 0xc */

// Only four-byte POD and pointer elements
template <class T> class vector : private __vector_imp<T> {
public:
    using __vector_imp<T>::insert;

    T* insert(T* position, const T& x)
    {
        unsigned int offset = position - begin();

        __vector_imp<T>::insert((unsigned int*)position, 1, (const unsigned int&)x);
        return begin() + offset;
    }

    ~vector()
    {
    }

    T* begin()
    {
        return (T*)__vector_imp<T>::begin();
    }

    T* end()
    {
        return (T*)__vector_imp<T>::end();
    }

    unsigned int size() const
    {
        return this->size_;
    }

    T& operator[](unsigned int n)
    {
        return reinterpret_cast<T&>(__vector_imp<T>::operator[](n));
    }

    T& at(unsigned int n)
    {
        return (T&)__vector_imp<T>::at(n);
    }

    void push_back(const T& x)
    {
        this->insert(__vector_imp<T>::end(), 1, (const unsigned int&)x);
    }
}; /* size 0xc */
}
#endif

#endif
