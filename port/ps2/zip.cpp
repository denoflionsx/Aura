#include "ps2/zip.h"

#include "ps2/memory.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef IMOQ_HAVE_MINIZ
#include <miniz.h>
#endif

namespace ps2 {

namespace {

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool seek(std::FILE* f, uint64_t at)
{
#ifdef _WIN32
    return _fseeki64(f, static_cast<long long>(at), SEEK_SET) == 0;
#else
    return fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
}

#ifdef IMOQ_HAVE_MINIZ
size_t read_at(void* opaque, mz_uint64 at, void* buf, size_t n)
{
    std::FILE* f = static_cast<std::FILE*>(opaque);
    return seek(f, at) ? std::fread(buf, 1, n, f) : 0;
}

size_t write_at(void* opaque, mz_uint64 at, const void* buf, size_t n)
{
    std::FILE* f = static_cast<std::FILE*>(opaque);
    return seek(f, at) ? std::fwrite(buf, 1, n, f) : 0;
}
#endif

} // namespace

std::FILE* (*g_open_content)(const char* address) = nullptr;
std::string (*g_content_name)(const char* address) = nullptr;

bool is_content(const std::string& path)
{
    return g_open_content && path.compare(0, 10, "content://") == 0;
}

std::FILE* open_file(const std::filesystem::path& path, const char* mode)
{
    if (g_open_content && is_content(path.u8string())) {
        return g_open_content(path.u8string().c_str());
    }
#ifdef _WIN32
    std::wstring m(mode, mode + std::strlen(mode));
    std::wstring name = path.wstring();
    if (name.size() >= 248 && name.rfind(L"\\\\?\\", 0) != 0) { // (longer ones open only in this form)
        std::error_code ec;
        const std::filesystem::path full = std::filesystem::absolute(path, ec);
        if (!ec) {
            name = std::filesystem::path(full).make_preferred().lexically_normal().wstring();
            name = name.rfind(L"\\\\", 0) == 0 ? L"\\\\?\\UNC" + name.substr(1) : L"\\\\?\\" + name;
        }
    }
    return _wfopen(name.c_str(), m.c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

ZipReader::~ZipReader()
{
#ifdef IMOQ_HAVE_MINIZ
    if (m_zip) {
        mz_zip_reader_end(static_cast<mz_zip_archive*>(m_zip));
        delete static_cast<mz_zip_archive*>(m_zip);
    }
#endif
    if (m_file) {
        std::fclose(m_file);
    }
}

bool ZipReader::open(const std::filesystem::path& path)
{
#ifdef IMOQ_HAVE_MINIZ
    HostAllocScope host_alloc;
    m_path = path;
    m_file = open_file(path, "rb");
    if (!m_file) {
        return false;
    }
    std::error_code ec;
    m_file_size = std::filesystem::file_size(path, ec);
    auto* zip = new mz_zip_archive();
    m_zip = zip;
    zip->m_pRead = read_at;
    zip->m_pIO_opaque = m_file;
    if (!mz_zip_reader_init(zip, m_file_size, 0)) {
        return false;
    }
    mz_uint count = mz_zip_reader_get_num_files(zip);
    for (mz_uint i = 0; i < count; i++) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(zip, i, &st) || st.m_is_directory) {
            continue;
        }
        if (st.m_method != 0 && st.m_method != MZ_DEFLATED) {
            continue;
        }
        // (its local header read at its first read, not here: a read per entry across the whole
        //  file, base.zip's 1,188 over 6.5 GB, at every open)
        Entry e;
        e.name = st.m_filename;
        std::replace(e.name.begin(), e.name.end(), '\\', '/'); // (zips written on Windows can separate with '\\')
        e.local = st.m_local_header_ofs;
        e.compressed = st.m_comp_size;
        e.size = st.m_uncomp_size;
        e.index = i;
        e.crc = st.m_crc32;
        e.deflated = st.m_method == MZ_DEFLATED;
        m_by_path[lower(e.name)] = m_entries.size();
        m_entries.push_back(e);
    }
    return true;
#else
    (void)path;
    return false;
#endif
}

// An entry's data offset, from its local header (whose name and extra field can differ from the
// central directory's) the first time it is read.
bool ZipReader::data_offset_locked(const Entry& e)
{
    if (e.data) {
        return true;
    }
    uint8_t local[30];
    if (!seek(m_file, e.local) || std::fread(local, 1, 30, m_file) != 30 || local[0] != 'P' || local[1] != 'K' || local[2] != 3 || local[3] != 4) {
        return false;
    }
    e.data = e.local + 30 + static_cast<uint64_t>(local[26] | local[27] << 8) + static_cast<uint64_t>(local[28] | local[29] << 8);
    return true;
}

const ZipReader::Entry* ZipReader::find(const std::string& lower_path) const
{
    auto it = m_by_path.find(lower_path);
    return it == m_by_path.end() ? nullptr : &m_entries[it->second];
}

size_t ZipReader::leave_out(const std::function<bool(const std::string& lower_path)>& out)
{
    HostAllocScope host_alloc;
    const size_t before = m_entries.size();
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [&](const Entry& e) { return out(lower(e.name)); }), m_entries.end());
    m_by_path.clear();
    for (size_t i = 0; i < m_entries.size(); i++) {
        m_by_path[lower(m_entries[i].name)] = i;
    }
    return before - m_entries.size();
}

bool ZipReader::read(const Entry& e, uint64_t from, size_t n, void* dst)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (e.deflated || from + n > e.size || !data_offset_locked(e)) {
        return false;
    }
    return seek(m_file, e.data + from) && std::fread(dst, 1, n, m_file) == n;
}

bool ZipReader::extract(const Entry& e, std::vector<uint8_t>* out)
{
    // A size deflate can't reach from its compressed bytes (at most about 1032:1), or more than a
    // game file could be, is a damaged or hostile archive: not allocated.
    if (e.size > (1ull << 31) || (e.deflated && e.size > e.compressed * 1040 + 4096)) {
        return false;
    }
#ifdef IMOQ_HAVE_MINIZ
    HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(m_mutex);
    out->assign(static_cast<size_t>(e.size), 0);
    if (!e.deflated) {
        return data_offset_locked(e) && seek(m_file, e.data) && std::fread(out->data(), 1, out->size(), m_file) == out->size();
    }
    return mz_zip_reader_extract_to_mem(static_cast<mz_zip_archive*>(m_zip), e.index, out->data(), out->size(), 0) != 0;
#else
    (void)e;
    (void)out;
    return false;
#endif
}

ZipWriter::~ZipWriter()
{
#ifdef IMOQ_HAVE_MINIZ
    if (m_zip) {
        mz_zip_writer_end(static_cast<mz_zip_archive*>(m_zip));
        delete static_cast<mz_zip_archive*>(m_zip);
    }
#endif
    if (m_file) {
        std::fclose(m_file);
    }
}

bool ZipWriter::open(const std::filesystem::path& path)
{
#ifdef IMOQ_HAVE_MINIZ
    m_file = open_file(path, "wb");
    if (!m_file) {
        return false;
    }
    auto* zip = new mz_zip_archive();
    m_zip = zip;
    zip->m_pWrite = write_at;
    zip->m_pIO_opaque = m_file;
    m_open = mz_zip_writer_init_v2(zip, 0, 0) != 0;
    return m_open;
#else
    (void)path;
    return false;
#endif
}

bool ZipWriter::add_deflated(const std::string& name, const std::vector<uint8_t>& raw_deflate, uint64_t size, uint32_t crc)
{
#ifdef IMOQ_HAVE_MINIZ
    return m_open && mz_zip_writer_add_mem_ex_v2(static_cast<mz_zip_archive*>(m_zip), name.c_str(), raw_deflate.data(), raw_deflate.size(), nullptr, 0,
                         MZ_DEFAULT_LEVEL | MZ_ZIP_FLAG_COMPRESSED_DATA, size, crc, nullptr, nullptr, 0, nullptr, 0);
#else
    (void)name;
    (void)raw_deflate;
    (void)size;
    (void)crc;
    return false;
#endif
}

bool ZipWriter::add_stored(const std::string& name, const void* data, size_t size)
{
#ifdef IMOQ_HAVE_MINIZ
    return m_open && mz_zip_writer_add_mem_ex(static_cast<mz_zip_archive*>(m_zip), name.c_str(), data, size, nullptr, 0, 0, 0, 0);
#else
    (void)name;
    (void)data;
    (void)size;
    return false;
#endif
}

bool ZipWriter::add_stored_stream(const std::string& name, uint64_t size, const std::function<size_t(uint64_t, void*, size_t)>& read)
{
#ifdef IMOQ_HAVE_MINIZ
    if (!m_open) {
        return false;
    }
    auto call = [](void* opaque, mz_uint64 ofs, void* buf, size_t n) -> size_t {
        return (*static_cast<const std::function<size_t(uint64_t, void*, size_t)>*>(opaque))(ofs, buf, n);
    };
    return mz_zip_writer_add_read_buf_callback(static_cast<mz_zip_archive*>(m_zip), name.c_str(), call, const_cast<std::function<size_t(uint64_t, void*, size_t)>*>(&read),
               size, nullptr, nullptr, 0, 0 | MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE, nullptr, 0, nullptr, 0) != 0;
#else
    (void)name;
    (void)size;
    (void)read;
    return false;
#endif
}

bool ZipWriter::finish()
{
#ifdef IMOQ_HAVE_MINIZ
    if (!m_open) {
        return false;
    }
    bool ok = mz_zip_writer_finalize_archive(static_cast<mz_zip_archive*>(m_zip)) != 0;
    mz_zip_writer_end(static_cast<mz_zip_archive*>(m_zip));
    delete static_cast<mz_zip_archive*>(m_zip);
    m_zip = nullptr;
    m_open = false;
    ok = std::fflush(m_file) == 0 && ok;
    std::fclose(m_file);
    m_file = nullptr;
    return ok;
#else
    return false;
#endif
}

std::vector<uint8_t> zip_deflate(const std::vector<uint8_t>& data, int level, uint32_t* crc)
{
    std::vector<uint8_t> out;
#ifdef IMOQ_HAVE_MINIZ
    HostAllocScope host_alloc;
    *crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, data.data(), data.size()));
    static const mz_uint probes[11] = { 0, 1, 6, 32, 16, 32, 128, 256, 512, 768, 1500 };
    mz_uint flags = probes[std::clamp(level, 0, 10)] | (level <= 3 ? TDEFL_GREEDY_PARSING_FLAG : 0);
    size_t len = 0;
    void* z = tdefl_compress_mem_to_heap(data.data(), data.size(), &len, static_cast<int>(flags));
    if (z) {
        out.assign(static_cast<uint8_t*>(z), static_cast<uint8_t*>(z) + len);
        mz_free(z);
    }
#else
    (void)data;
    (void)level;
    *crc = 0;
#endif
    return out;
}

} // namespace ps2
