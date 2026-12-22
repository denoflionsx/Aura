#!/usr/bin/env python3
"""Sends an app bundle to a Google Play track: tools/play_upload.py BUNDLE --track internal --name 1.2.3

The service account's JSON key is in PLAY_SERVICE_ACCOUNT_JSON (docs/android.md, "Uploads to Google Play").
Only Python's own library and openssl, so the key goes to no one else's code. Play takes a bundle by API only once
the app has one uploaded by hand in the Play Console."""
import argparse
import base64
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
API = "https://androidpublisher.googleapis.com/androidpublisher/v3/applications"
UPLOAD = "https://androidpublisher.googleapis.com/upload/androidpublisher/v3/applications"
SCOPE = "https://www.googleapis.com/auth/androidpublisher"


def package_name():
    manifest = (ROOT / "port/android/AndroidManifest.xml").read_text()
    return re.search(r'package="([^"]+)"', manifest).group(1)


def b64(data):
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def request(url, data=None, method=None, headers=None, timeout=60):
    req = urllib.request.Request(url, data=data, method=method, headers=headers or {})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as response:
            body = response.read()
    except urllib.error.HTTPError as e:
        sys.exit(f"{method or 'GET'} {url.split('?')[0]}: {e.code}\n{e.read().decode(errors='replace')}")
    return json.loads(body) if body else {}


def access_token(account):
    """A service account's token: a JWT signed with its key, exchanged at Google's token address."""
    now = int(time.time())
    header = b64(json.dumps({"alg": "RS256", "typ": "JWT"}).encode())
    claims = b64(json.dumps({"iss": account["client_email"], "scope": SCOPE, "aud": account["token_uri"],
                             "iat": now, "exp": now + 3600}).encode())
    unsigned = f"{header}.{claims}".encode()
    with tempfile.TemporaryDirectory() as folder:  # (0700: only this user reads the key)
        key = Path(folder) / "key.pem"
        with open(os.open(key, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:
            f.write(account["private_key"])
        signature = subprocess.run(["openssl", "dgst", "-sha256", "-sign", key], input=unsigned,
                                   capture_output=True, check=True).stdout
    form = urllib.parse.urlencode({"grant_type": "urn:ietf:params:oauth:grant-type:jwt-bearer",
                                   "assertion": f"{unsigned.decode()}.{b64(signature)}"}).encode()
    return request(account["token_uri"], form, "POST",
                   {"Content-Type": "application/x-www-form-urlencoded"})["access_token"]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--track", default="internal", help="internal, alpha (closed), beta (open) or production")
    parser.add_argument("--name", required=True, help="the release's name in the Play Console")
    parser.add_argument("--status", default="completed",
                        help="completed (to everyone on the track) or draft (to roll out in the Play Console)")
    args = parser.parse_args()

    secret = os.environ.get("PLAY_SERVICE_ACCOUNT_JSON")
    if not secret:
        sys.exit("PLAY_SERVICE_ACCOUNT_JSON has no service account key (docs/android.md)")
    account = json.loads(secret)
    auth = {"Authorization": f"Bearer {access_token(account)}"}
    app = package_name()

    # An edit gathers the changes, and the commit makes them all at once
    edit = request(f"{API}/{app}/edits", b"{}", "POST", {**auth, "Content-Type": "application/json"})["id"]
    with open(args.bundle, "rb") as f:
        bundle = request(f"{UPLOAD}/{app}/edits/{edit}/bundles?uploadType=media", f, "POST",
                         {**auth, "Content-Type": "application/octet-stream",
                          "Content-Length": str(args.bundle.stat().st_size)}, timeout=1800)
    code = str(bundle["versionCode"])
    print(f"{args.bundle.name}: version code {code}")
    release = {"name": args.name, "versionCodes": [code], "status": args.status}
    request(f"{API}/{app}/edits/{edit}/tracks/{args.track}",
            json.dumps({"track": args.track, "releases": [release]}).encode(), "PUT",
            {**auth, "Content-Type": "application/json"})
    request(f"{API}/{app}/edits/{edit}:commit", b"", "POST", auth)
    print(f"{app} {args.name} is on the {args.track} track ({args.status})")


if __name__ == "__main__":
    main()
