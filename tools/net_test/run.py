#!/usr/bin/env python3
"""The game's network code against the servers' (net_test.cpp): builds and starts the host, a host
listed on a lobby, and the lobby (mmo/net), all on 127.0.0.1, then runs net_test.

    python3 tools/net_test/run.py build/linux-headless/net_test [LOSS_PERCENT]
"""
import os
import shutil
import socket
import subprocess
import sys
from pathlib import Path

MMO = Path(__file__).resolve().parents[2] / 'mmo'
CONTENT = '0123456789abcdef0123456789abcdef01234567'


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def main():
    loss = sys.argv[2] if len(sys.argv) > 2 else '20'
    cargo = shutil.which('cargo') or os.path.expanduser('~/.cargo/bin/cargo')
    subprocess.run([cargo, 'build', '-q', '-p', 'imoq_net', '--bin', 'imoq_mmo_lobby', '--example', 'test_host'], cwd=MMO, check=True)
    out = Path(os.environ.get('CARGO_TARGET_DIR', MMO / 'target')) / 'debug'
    port, lobby_port, listed_port = free_port(), free_port(), free_port()
    lobby = f'127.0.0.1:{lobby_port}'
    started = []

    def start(*args):
        p = subprocess.Popen([str(a) for a in args], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        started.append(p)
        return p

    try:
        start(out / 'imoq_mmo_lobby', '--port', lobby_port, '--no-websocket', '--bind', '127.0.0.1')
        host = start(out / 'examples' / 'test_host', port, loss, 7, CONTENT)
        listed = start(out / 'examples' / 'test_host', listed_port, 0, 7, CONTENT, lobby)
        for h in (host, listed):
            if h.stdout.readline().strip() != 'ready':
                sys.exit("the test's host didn't start")
        test = start(sys.argv[1], port, loss, lobby)
        for line in test.stdout:
            if line.startswith('the host may go'):
                host.stdin.close()
                host.wait(5)
                test.stdin.write('\n')
                test.stdin.flush()
            else:
                print(line, end='', flush=True)
        sys.exit(test.wait())
    finally:
        for p in started:
            if p.poll() is None:
                p.kill()


if __name__ == '__main__':
    main()
