#include "ps2/zip.h"

#ifdef IMOQ_HAVE_LIBDEFLATE
#include <libdeflate.h>
#endif
#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace ps2 {

bool Inflate(const void* input, size_t bytes, void* output, size_t size, bool zlib_header)
{
#ifdef IMOQ_HAVE_LIBDEFLATE
    auto* decoder = libdeflate_alloc_decompressor();
    if (!decoder) {
        return false;
    }
    const auto decompress = zlib_header ? libdeflate_zlib_decompress : libdeflate_deflate_decompress;
    const auto result = decompress(decoder, input, bytes, output, size, nullptr);
    libdeflate_free_decompressor(decoder);
    return result == LIBDEFLATE_SUCCESS;
#elif defined(IMOQ_HAVE_MINIZ)
    const int flags = zlib_header ? TINFL_FLAG_PARSE_ZLIB_HEADER : 0;
    const auto written = tinfl_decompress_mem_to_mem(output, size, input, bytes, flags);
    return written != TINFL_DECOMPRESS_MEM_TO_MEM_FAILED && written == size;
#else
    return false;
#endif
}

} // namespace ps2
