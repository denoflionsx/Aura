// TLS over a connected TCP socket, with the system's own TLS: SChannel on Windows, the system's
// OpenSSL (libssl, loaded at run time) elsewhere. Nothing is bundled. The server's certificate is
// checked against the system's trusted roots and the host name, unless `verify` is false (test
// builds only: a local server with a self-signed certificate).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace tls {

class Session {
public:
    virtual ~Session() = default;
    // All of it, or false.
    virtual bool send(const char* data, size_t size) = 0;
    // Waits for some data: its length, 0 when the server closed, -1 on an error.
    virtual int recv(char* out, size_t size) = 0;
    // Decrypted data waiting (recv returns at once).
    virtual bool pending() const = 0;
};

// `socket` is a connected SOCKET / file descriptor; the session doesn't close it.
std::unique_ptr<Session> connect(uintptr_t socket, const std::string& host, bool verify, std::string* why);

} // namespace tls
