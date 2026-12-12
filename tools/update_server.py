#!/usr/bin/env python3
"""A small HTTPS server for testing the updaters (the game's, port/host/updater.cpp, and the
server's, mmo/server/src/update.rs): serves a
folder (dist/ by default, where tools/package.py writes the packages and update.json, and
tools/build_mmo.sh package the server's and server-update.json).

Only Python's standard library: no openssl, no packages. On first start it makes its own
certificate (a self-signed RSA one, written by hand below), naming this machine's host name and
addresses, and keeps it, so games that trust it keep doing so. They trust it through either:
    imoq.ini: update-ca = <the certificate file>         (relative: to the game's folder)
    building the game with IMOQ_UPDATE_CA=<the certificate file>  (tools/package.py)
    imoq_mmo.ini: update-ca = <the certificate file>     (the server)

    python3 tools/update_server.py [--dir DIR] [--port 8443] [--name HOST_OR_IP ...] [--state DIR]

--name adds names the certificate covers (as clients reach the server: a public address or a
DNS name); a name it doesn't cover yet makes a new certificate, which games must then trust
again. The certificate and key live in --state (build/update_server by default).
"""
import base64
import datetime
import hashlib
import http.server
import ipaddress
import json
import os
import secrets
import socket
import ssl
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---- RSA ----


def is_prime(n):
    if n < 2:
        return False
    for p in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % p == 0:
            return n == p
    d, r = n - 1, 0
    while d % 2 == 0:
        d //= 2
        r += 1
    for _ in range(40):  # Miller-Rabin
        x = pow(secrets.randbelow(n - 3) + 2, d, n)
        if x in (1, n - 1):
            continue
        for _ in range(r - 1):
            x = pow(x, 2, n)
            if x == n - 1:
                break
        else:
            return False
    return True


def prime(bits):
    while True:
        n = secrets.randbits(bits) | (3 << (bits - 2)) | 1  # top two bits: n*m has all its bits
        if is_prime(n):
            return n


def rsa_key(bits=2048, e=65537):
    while True:
        p, q = prime(bits // 2), prime(bits // 2)
        phi = (p - 1) * (q - 1)
        if p != q and phi % e:
            d = pow(e, -1, phi)
            return dict(n=p * q, e=e, d=d, p=p, q=q, dp=d % (p - 1), dq=d % (q - 1), qi=pow(q, -1, p))


# ---- DER (X.690), as much as a certificate needs ----


def tlv(tag, body):
    n = len(body)
    if n < 0x80:
        size = bytes([n])
    else:
        b = n.to_bytes((n.bit_length() + 7) // 8, "big")
        size = bytes([0x80 | len(b)]) + b
    return bytes([tag]) + size + body


def integer(v):
    return tlv(0x02, v.to_bytes(v.bit_length() // 8 + 1, "big"))  # a leading 0 keeps it positive


def seq(*items):
    return tlv(0x30, b"".join(items))


def oid(dotted):
    parts = [int(x) for x in dotted.split(".")]
    out = bytes([parts[0] * 40 + parts[1]])
    for p in parts[2:]:
        b = [p & 0x7F]
        while p > 0x7F:
            p >>= 7
            b.append(0x80 | (p & 0x7F))
        out += bytes(reversed(b))
    return tlv(0x06, out)


NULL = b"\x05\x00"


def bits(data, unused=0):
    return tlv(0x03, bytes([unused]) + data)


def octets(data):
    return tlv(0x04, data)


def utf8(s):
    return tlv(0x0C, s.encode())


def utc_time(t):
    return tlv(0x17, t.strftime("%y%m%d%H%M%SZ").encode())


def explicit(n, body):
    return tlv(0xA0 | n, body)


def extension(id, value, critical=False):
    return seq(oid(id), *([b"\x01\x01\xff"] if critical else []), octets(value))


def certificate(key, names):
    sha256_rsa = seq(oid("1.2.840.113549.1.1.11"), NULL)
    name = seq(tlv(0x31, seq(oid("2.5.4.3"), utf8("IMOQ test update server"))))
    now = datetime.datetime.now(datetime.timezone.utc)
    validity = seq(utc_time(now - datetime.timedelta(days=1)), utc_time(now + datetime.timedelta(days=3650)))
    public = seq(integer(key["n"]), integer(key["e"]))
    spki = seq(seq(oid("1.2.840.113549.1.1.1"), NULL), bits(public))
    alt = b""
    for n in names:
        try:
            alt += tlv(0x87, ipaddress.ip_address(n).packed)  # iPAddress
        except ValueError:
            alt += tlv(0x82, n.encode())  # dNSName
    exts = seq(
        extension("2.5.29.19", seq(b"\x01\x01\xff"), critical=True),  # basicConstraints: CA (it is its own anchor)
        extension("2.5.29.15", bits(b"\xa4", 2), critical=True),  # keyUsage: digitalSignature, keyEncipherment, keyCertSign
        extension("2.5.29.37", seq(oid("1.3.6.1.5.5.7.3.1"))),  # extKeyUsage: serverAuth
        extension("2.5.29.17", seq(alt)),  # subjectAltName
    )
    tbs = seq(explicit(0, integer(2)), integer(secrets.randbits(63)), sha256_rsa, name, validity, name, spki, explicit(3, exts))
    # PKCS #1 v1.5 signature: 00 01 FF.. 00 DigestInfo
    digest = seq(seq(oid("2.16.840.1.101.3.4.2.1"), NULL), octets(hashlib.sha256(tbs).digest()))
    k = (key["n"].bit_length() + 7) // 8
    em = b"\x00\x01" + b"\xff" * (k - len(digest) - 3) + b"\x00" + digest
    sig = pow(int.from_bytes(em, "big"), key["d"], key["n"]).to_bytes(k, "big")
    return seq(tbs, sha256_rsa, bits(sig))


def pem(kind, der):
    b = base64.b64encode(der).decode()
    return f"-----BEGIN {kind}-----\n" + "\n".join(b[i : i + 64] for i in range(0, len(b), 64)) + f"\n-----END {kind}-----\n"


def private_key_der(k):
    return seq(*(integer(v) for v in (0, k["n"], k["e"], k["d"], k["p"], k["q"], k["dp"], k["dq"], k["qi"])))


# ---- the server ----


def local_names():
    names = {"localhost", "127.0.0.1", socket.gethostname()}
    try:
        names.update(socket.gethostbyname_ex(socket.gethostname())[2])
    except OSError:
        pass
    try:  # the address of the default route (sends nothing)
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("192.0.2.1", 9))
        names.add(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    return names


def ensure_certificate(state, names):
    os.makedirs(state, exist_ok=True)
    cert, key, info = (os.path.join(state, f) for f in ("cert.pem", "key.pem", "names.json"))
    try:
        with open(info) as f:
            have = set(json.load(f))
        if names <= have and os.path.exists(cert) and os.path.exists(key):
            return cert, key, have, False
        names |= have
    except (OSError, ValueError):
        pass
    print("making a certificate (an RSA key: a few seconds)...", flush=True)
    k = rsa_key()
    with open(key, "w") as f:
        f.write(pem("RSA PRIVATE KEY", private_key_der(k)))
    os.chmod(key, 0o600)
    with open(cert, "w") as f:
        f.write(pem("CERTIFICATE", certificate(k, sorted(names))))
    with open(info, "w") as f:
        json.dump(sorted(names), f)
    return cert, key, names, True


class Handler(http.server.SimpleHTTPRequestHandler):
    def list_directory(self, path):  # files only by name
        self.send_error(404)

    def log_message(self, fmt, *args):
        sys.stderr.write(f"{self.address_string()} {fmt % args}\n")


def main():
    sys.stdout.reconfigure(line_buffering=True)  # shown as it comes, to a log file too
    args = sys.argv[1:]

    def opt(flag, default=None, many=False):
        out = []
        while flag in args:
            i = args.index(flag)
            out.append(args[i + 1])
            del args[i : i + 2]
        return out if many else (out[-1] if out else default)

    serve = os.path.abspath(opt("--dir", os.path.join(ROOT, "dist")))
    port = int(opt("--port", "8443"))
    state = os.path.abspath(opt("--state", os.path.join(ROOT, "build", "update_server")))
    extra = set(opt("--name", many=True))
    if args:
        raise SystemExit(__doc__)
    cert, key, names, new = ensure_certificate(state, local_names() | extra)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(cert, key)
    httpd = http.server.ThreadingHTTPServer(("0.0.0.0", port), lambda *a, **kw: Handler(*a, directory=serve, **kw))
    httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
    host = next((n for n in sorted(names) if n[0].isdigit() and not n.startswith("127.")), "localhost")
    print(f"serving {serve} on https://<name>:{port}/")
    print(f"certificate: {cert}{' (new: games must trust it again)' if new else ''}")
    print(f"  it covers: {', '.join(sorted(names))}")
    if not os.path.exists(os.path.join(serve, "update.json")):
        print(f"note: no update.json in {serve} yet (python3 tools/package.py all)")
    print("games: imoq.ini")
    print(f"  update-url = https://{host}:{port}/update.json")
    print(f"  update-ca = <a copy of the certificate, next to the game>")
    print(f"or packages that have both: IMOQ_UPDATE_URL=https://{host}:{port}/update.json IMOQ_UPDATE_CA={cert} python3 tools/package.py all")
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
