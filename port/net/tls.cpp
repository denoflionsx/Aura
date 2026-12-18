// TLS with the system's own library (tls.h): SChannel on Windows, libssl elsewhere.
#include "net/tls.h"

#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define SECURITY_WIN32
#include <winsock2.h>
#include <windows.h>
#include <schannel.h>
#include <security.h>
#include <sspi.h>
#elif !defined(__EMSCRIPTEN__)
#include <dlfcn.h>
#include <sys/socket.h>
#endif

namespace tls {

#ifdef _WIN32

namespace {

std::string hex(long v)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%08lx", static_cast<unsigned long>(v));
    return buf;
}

class Schannel final : public Session {
public:
    ~Schannel() override
    {
        if (m_have_ctx) {
            DeleteSecurityContext(&m_ctx);
        }
        if (m_have_cred) {
            FreeCredentialsHandle(&m_cred);
        }
    }

    bool open(SOCKET s, const std::string& host, bool verify, std::string* why)
    {
        m_s = s;
        SCHANNEL_CRED cred {};
        cred.dwVersion = SCHANNEL_CRED_VERSION;
        cred.dwFlags = SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO
            | (verify ? SCH_CRED_AUTO_CRED_VALIDATION : SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_SERVERNAME_CHECK);
        TimeStamp expiry;
        SECURITY_STATUS st = AcquireCredentialsHandleA(nullptr, const_cast<char*>(UNISP_NAME_A), SECPKG_CRED_OUTBOUND, nullptr, &cred, nullptr, nullptr, &m_cred, &expiry);
        if (st != SEC_E_OK) {
            *why = "no TLS credentials (" + hex(st) + ")";
            return false;
        }
        m_have_cred = true;
        const DWORD want = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_EXTENDED_ERROR
            | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM;
        bool first = true;
        for (;;) {
            SecBuffer in[2] {};
            in[0].BufferType = SECBUFFER_TOKEN;
            in[0].pvBuffer = m_raw.data();
            in[0].cbBuffer = static_cast<unsigned long>(m_raw.size());
            in[1].BufferType = SECBUFFER_EMPTY;
            SecBufferDesc in_desc { SECBUFFER_VERSION, 2, in };
            SecBuffer out[1] {};
            out[0].BufferType = SECBUFFER_TOKEN;
            SecBufferDesc out_desc { SECBUFFER_VERSION, 1, out };
            DWORD got_flags = 0;
            st = InitializeSecurityContextA(&m_cred, first ? nullptr : &m_ctx, const_cast<char*>(host.c_str()), want, 0, 0,
                first ? nullptr : &in_desc, 0, first ? &m_ctx : nullptr, &out_desc, &got_flags, &expiry);
            if (first) {
                m_have_ctx = st == SEC_I_CONTINUE_NEEDED || st == SEC_E_OK;
            }
            first = false;
            if (out[0].cbBuffer && out[0].pvBuffer) {
                bool sent = send_raw(static_cast<const char*>(out[0].pvBuffer), out[0].cbBuffer);
                FreeContextBuffer(out[0].pvBuffer);
                if (!sent) {
                    *why = "the connection dropped during the TLS handshake";
                    return false;
                }
            }
            if (st == SEC_E_INCOMPLETE_MESSAGE) {
                if (!read_raw()) {
                    *why = "the connection dropped during the TLS handshake";
                    return false;
                }
                continue;
            }
            if (st != SEC_E_OK && st != SEC_I_CONTINUE_NEEDED) {
                *why = st == SEC_E_UNTRUSTED_ROOT || st == SEC_E_CERT_UNKNOWN || st == SEC_E_WRONG_PRINCIPAL || st == SEC_E_CERT_EXPIRED
                    ? "the server's certificate isn't trusted (" + hex(st) + ")"
                    : "the TLS handshake failed (" + hex(st) + ")";
                return false;
            }
            keep_extra(in[1]);
            if (st == SEC_E_OK) {
                break;
            }
            if (m_raw.empty() && !read_raw()) { // (SEC_I_CONTINUE_NEEDED: the server's next part)
                *why = "the connection dropped during the TLS handshake";
                return false;
            }
        }
        if (QueryContextAttributesA(&m_ctx, SECPKG_ATTR_STREAM_SIZES, &m_sizes) != SEC_E_OK) {
            *why = "TLS stream sizes unknown";
            return false;
        }
        return true;
    }

    bool send(const char* data, size_t size) override
    {
        while (size) {
            size_t n = size < m_sizes.cbMaximumMessage ? size : m_sizes.cbMaximumMessage;
            std::vector<char> rec(m_sizes.cbHeader + n + m_sizes.cbTrailer);
            std::memcpy(rec.data() + m_sizes.cbHeader, data, n);
            SecBuffer b[4] {};
            b[0] = { m_sizes.cbHeader, SECBUFFER_STREAM_HEADER, rec.data() };
            b[1] = { static_cast<unsigned long>(n), SECBUFFER_DATA, rec.data() + m_sizes.cbHeader };
            b[2] = { m_sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, rec.data() + m_sizes.cbHeader + n };
            b[3].BufferType = SECBUFFER_EMPTY;
            SecBufferDesc desc { SECBUFFER_VERSION, 4, b };
            if (EncryptMessage(&m_ctx, 0, &desc, 0) != SEC_E_OK || !send_raw(rec.data(), b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer)) {
                return false;
            }
            data += n;
            size -= n;
        }
        return true;
    }

    int recv(char* out, size_t size) override
    {
        while (m_plain.empty()) {
            if (m_closed) {
                return 0;
            }
            if (!m_raw.empty()) {
                SecBuffer b[4] {};
                b[0] = { static_cast<unsigned long>(m_raw.size()), SECBUFFER_DATA, m_raw.data() };
                b[1].BufferType = b[2].BufferType = b[3].BufferType = SECBUFFER_EMPTY;
                SecBufferDesc desc { SECBUFFER_VERSION, 4, b };
                SECURITY_STATUS st = DecryptMessage(&m_ctx, &desc, 0, nullptr);
                if (st == SEC_E_OK || st == SEC_I_CONTEXT_EXPIRED || st == SEC_I_RENEGOTIATE) {
                    std::vector<char> extra;
                    for (const SecBuffer& x : b) {
                        if (x.BufferType == SECBUFFER_DATA && x.cbBuffer) {
                            const char* p = static_cast<const char*>(x.pvBuffer);
                            m_plain.insert(m_plain.end(), p, p + x.cbBuffer);
                        }
                        else if (x.BufferType == SECBUFFER_EXTRA && x.cbBuffer) {
                            const char* p = static_cast<const char*>(x.pvBuffer);
                            extra.assign(p, p + x.cbBuffer);
                        }
                    }
                    m_raw.swap(extra);
                    if (st == SEC_I_CONTEXT_EXPIRED) {
                        m_closed = true; // (the server's close_notify)
                    }
                    else if (st == SEC_I_RENEGOTIATE && !renegotiate()) {
                        return -1;
                    }
                    continue;
                }
                if (st != SEC_E_INCOMPLETE_MESSAGE) {
                    return -1;
                }
            }
            int n = read_raw_n();
            if (n <= 0) {
                return n;
            }
        }
        size_t n = size < m_plain.size() ? size : m_plain.size();
        std::memcpy(out, m_plain.data(), n);
        m_plain.erase(m_plain.begin(), m_plain.begin() + static_cast<long>(n));
        return static_cast<int>(n);
    }

    bool pending() const override { return !m_plain.empty(); }

private:
    // TLS 1.3's after-handshake messages (new session tickets) come as SEC_I_RENEGOTIATE: the
    // context takes them with an empty token (what's left over is in m_raw already).
    bool renegotiate()
    {
        SecBuffer in[2] {};
        in[0] = { static_cast<unsigned long>(m_raw.size()), SECBUFFER_TOKEN, m_raw.data() };
        in[1].BufferType = SECBUFFER_EMPTY;
        SecBufferDesc in_desc { SECBUFFER_VERSION, 2, in };
        SecBuffer out[1] {};
        out[0].BufferType = SECBUFFER_TOKEN;
        SecBufferDesc out_desc { SECBUFFER_VERSION, 1, out };
        DWORD got_flags = 0;
        TimeStamp expiry;
        const DWORD want = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_EXTENDED_ERROR
            | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM;
        SECURITY_STATUS st = InitializeSecurityContextA(&m_cred, &m_ctx, nullptr, want, 0, 0, &in_desc, 0, nullptr, &out_desc, &got_flags, &expiry);
        if (out[0].cbBuffer && out[0].pvBuffer) {
            send_raw(static_cast<const char*>(out[0].pvBuffer), out[0].cbBuffer);
            FreeContextBuffer(out[0].pvBuffer);
        }
        if (st != SEC_E_OK && st != SEC_I_CONTINUE_NEEDED) {
            return false;
        }
        keep_extra(in[1]);
        return true;
    }

    void keep_extra(const SecBuffer& b)
    {
        if (b.BufferType == SECBUFFER_EXTRA && b.cbBuffer) {
            m_raw.erase(m_raw.begin(), m_raw.end() - static_cast<long>(b.cbBuffer));
        }
        else {
            m_raw.clear();
        }
    }

    bool send_raw(const char* data, size_t size)
    {
        while (size) {
            int n = ::send(m_s, data, static_cast<int>(size), 0);
            if (n <= 0) {
                return false;
            }
            data += n;
            size -= static_cast<size_t>(n);
        }
        return true;
    }

    int read_raw_n()
    {
        char buf[16384];
        int n = ::recv(m_s, buf, sizeof buf, 0);
        if (n > 0) {
            m_raw.insert(m_raw.end(), buf, buf + n);
        }
        return n < 0 ? -1 : n;
    }

    bool read_raw() { return read_raw_n() > 0; }

    SOCKET m_s = INVALID_SOCKET;
    CredHandle m_cred {};
    CtxtHandle m_ctx {};
    bool m_have_cred = false, m_have_ctx = false, m_closed = false;
    SecPkgContext_StreamSizes m_sizes {};
    std::vector<char> m_raw;   // from the socket, not yet decrypted
    std::vector<char> m_plain; // decrypted, not yet taken
};

} // namespace

std::unique_ptr<Session> connect(uintptr_t socket, const std::string& host, bool verify, std::string* why)
{
    auto s = std::make_unique<Schannel>();
    if (!s->open(static_cast<SOCKET>(socket), host, verify, why)) {
        return nullptr;
    }
    return s;
}

#elif defined(__EMSCRIPTEN__)

std::unique_ptr<Session> connect(uintptr_t, const std::string&, bool, std::string* why)
{
    *why = "no TLS in the browser build";
    return nullptr;
}

#else

namespace {

// libssl's functions this needs, looked up once (OpenSSL 1.1.1 or 3).
struct Ssl {
    int (*init_ssl)(uint64_t, const void*);
    const void* (*client_method)();
    void* (*ctx_new)(const void*);
    void (*ctx_free)(void*);
    int (*ctx_default_paths)(void*);
    void (*ctx_set_verify)(void*, int, void*);
    void* (*ssl_new)(void*);
    void (*ssl_free)(void*);
    int (*set_fd)(void*, int);
    long (*ctrl)(void*, int, long, void*);
    int (*set1_host)(void*, const char*);
    int (*do_connect)(void*);
    int (*read)(void*, void*, int);
    int (*write)(void*, const void*, int);
    int (*pending)(const void*);
    int (*get_error)(const void*, int);
    long (*verify_result)(const void*);
    int (*do_shutdown)(void*);
    bool ok = false;
};

const Ssl* ssl()
{
    static Ssl s = [] {
        Ssl l {};
        void* lib = nullptr;
        for (const char* name : { "libssl.so.3", "libssl.so.1.1", "libssl.so" }) {
            if ((lib = dlopen(name, RTLD_NOW | RTLD_LOCAL))) {
                break;
            }
        }
        if (!lib) {
            return l;
        }
        auto get = [&](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(lib, name));
            return f != nullptr;
        };
        l.ok = get(l.init_ssl, "OPENSSL_init_ssl") && get(l.client_method, "TLS_client_method") && get(l.ctx_new, "SSL_CTX_new")
            && get(l.ctx_free, "SSL_CTX_free") && get(l.ctx_default_paths, "SSL_CTX_set_default_verify_paths")
            && get(l.ctx_set_verify, "SSL_CTX_set_verify") && get(l.ssl_new, "SSL_new") && get(l.ssl_free, "SSL_free")
            && get(l.set_fd, "SSL_set_fd") && get(l.ctrl, "SSL_ctrl") && get(l.set1_host, "SSL_set1_host")
            && get(l.do_connect, "SSL_connect") && get(l.read, "SSL_read") && get(l.write, "SSL_write")
            && get(l.pending, "SSL_pending") && get(l.get_error, "SSL_get_error") && get(l.verify_result, "SSL_get_verify_result")
            && get(l.do_shutdown, "SSL_shutdown");
        if (l.ok) {
            l.init_ssl(0, nullptr);
        }
        return l;
    }();
    return &s;
}

constexpr int kVerifyPeer = 1;               // SSL_VERIFY_PEER
constexpr int kSetTlsextHostname = 55;       // SSL_CTRL_SET_TLSEXT_HOSTNAME
constexpr long kHostName = 0;                // TLSEXT_NAMETYPE_host_name
constexpr int kErrorZeroReturn = 6;          // SSL_ERROR_ZERO_RETURN

class OpenSsl final : public Session {
public:
    ~OpenSsl() override
    {
        if (m_ssl) {
            ssl()->ssl_free(m_ssl);
        }
        if (m_ctx) {
            ssl()->ctx_free(m_ctx);
        }
    }

    bool open(int fd, const std::string& host, bool verify, std::string* why)
    {
        const Ssl* l = ssl();
        if (!l->ok) {
            *why = "no TLS: the system's OpenSSL (libssl.so.3) isn't there";
            return false;
        }
        m_ctx = l->ctx_new(l->client_method());
        if (!m_ctx) {
            *why = "no TLS context";
            return false;
        }
        if (verify) {
            l->ctx_default_paths(m_ctx);
            l->ctx_set_verify(m_ctx, kVerifyPeer, nullptr);
        }
        m_ssl = l->ssl_new(m_ctx);
        if (!m_ssl || l->set_fd(m_ssl, fd) != 1) {
            *why = "no TLS session";
            return false;
        }
        l->ctrl(m_ssl, kSetTlsextHostname, kHostName, const_cast<char*>(host.c_str()));
        if (verify) {
            l->set1_host(m_ssl, host.c_str());
        }
        if (l->do_connect(m_ssl) != 1) {
            long v = l->verify_result(m_ssl);
            *why = v != 0 ? "the server's certificate isn't trusted (verify error " + std::to_string(v) + ")" : "the TLS handshake failed";
            return false;
        }
        return true;
    }

    bool send(const char* data, size_t size) override
    {
        while (size) {
            int n = ssl()->write(m_ssl, data, static_cast<int>(size));
            if (n <= 0) {
                return false;
            }
            data += n;
            size -= static_cast<size_t>(n);
        }
        return true;
    }

    int recv(char* out, size_t size) override
    {
        int n = ssl()->read(m_ssl, out, static_cast<int>(size));
        if (n > 0) {
            return n;
        }
        return ssl()->get_error(m_ssl, n) == kErrorZeroReturn ? 0 : -1;
    }

    bool pending() const override { return ssl()->pending(m_ssl) > 0; }

private:
    void* m_ctx = nullptr;
    void* m_ssl = nullptr;
};

} // namespace

std::unique_ptr<Session> connect(uintptr_t socket, const std::string& host, bool verify, std::string* why)
{
    auto s = std::make_unique<OpenSsl>();
    if (!s->open(static_cast<int>(socket), host, verify, why)) {
        return nullptr;
    }
    return s;
}

#endif

} // namespace tls
