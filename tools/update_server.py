#!/usr/bin/env python3
"""Serve Aura packages over HTTPS for local updater tests."""
import argparse
import base64
import datetime
import functools
import hashlib
import http.server
import ipaddress
import json
import secrets
import socket
import ssl
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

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
    name = seq(tlv(0x31, seq(oid("2.5.4.3"), utf8("Aura test update server"))))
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


def server_names(bind):
    names = {"localhost", "127.0.0.1"}
    if bind != "0.0.0.0":
        return bind, names | {bind}
    hostname = socket.gethostname()
    try:
        addresses = socket.gethostbyname_ex(hostname)[2]
    except OSError:
        addresses = []
    try:  # the address of the default route (sends nothing)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
            route.connect(("192.0.2.1", 9))
            addresses.insert(0, route.getsockname()[0])
    except OSError:
        pass
    host = next((ip for ip in addresses if ip != "0.0.0.0" and not ip.startswith("127.")), "localhost")
    return host, names | {hostname, *addresses}


def ensure_certificate(state, names):
    state.mkdir(parents=True, exist_ok=True)
    cert, key, info = (state / f for f in ("cert.pem", "key.pem", "names.json"))
    try:
        have = set(json.loads(info.read_text(encoding="utf-8")))
        if names <= have and cert.is_file() and key.is_file():
            return cert, key, have, False
        names |= have
    except (OSError, ValueError):
        pass
    print("making a certificate (an RSA key: a few seconds)...", flush=True)
    k = rsa_key()
    key.write_text(pem("RSA PRIVATE KEY", private_key_der(k)), encoding="ascii")
    key.chmod(0o600)
    cert.write_text(pem("CERTIFICATE", certificate(k, sorted(names))), encoding="ascii")
    info.write_text(json.dumps(sorted(names)), encoding="utf-8")
    return cert, key, names, True


class Handler(http.server.SimpleHTTPRequestHandler):
    def list_directory(self, path):  # files only by name
        self.send_error(404)

    def log_message(self, fmt, *args):
        sys.stderr.write(f"{self.address_string()} {fmt % args}\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, default=ROOT / "dist")
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8443)
    parser.add_argument("--state", type=Path, default=ROOT / "build" / "update_server")
    parser.add_argument("--name", action="append", default=[], help="additional DNS name or IP for the certificate")
    args = parser.parse_args()
    serve = args.dir.resolve()
    state = args.state.resolve()
    if not serve.is_dir():
        parser.error(f"No package directory at {serve}")
    if state.is_relative_to(serve):
        parser.error("Keep the TLS private key outside the directory being served.")
    host, names = server_names(args.bind)
    cert, key, names, new = ensure_certificate(state, names | set(args.name))
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(cert, key)
    handler = functools.partial(Handler, directory=serve)
    with http.server.ThreadingHTTPServer((args.bind, args.port), handler) as server:
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
        url = f"https://{host}:{server.server_port}"
        print(f"Serving {serve} at {url}")
        print("Certificate names:", ", ".join(sorted(names)))
        if new:
            print("New certificate. Replace any older copy on the client.")
        print(f"update-ca = {cert}")
        print(f"update-url = {url}/update.json")
        print(f"Server packages use {url}/server-update.json", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
