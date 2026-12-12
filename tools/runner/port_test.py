#!/usr/bin/env python3
"""Run the decomp's test scenarios (tools/runner/pcsx2_test.py, story_vol1-4.py, side_vol1-4.py) on
the PC port instead of PCSX2.

The port serves the same test hook over PINE (--test-hook; port/ps2/pine_server.cpp) at fixed
addresses (port/game/test_hook.cpp), so pcsx2_test.py's driver (its --pine half) runs unchanged;
this script is the half that launched PCSX2: it starts the game, hands the driver those addresses,
keeps a copy of the save after each story group and closes the game at the end.

The game runs in a window, so a failing run can be watched (--headless for none). Its card is
<work>/memcard; story saves are kept in build/story-saves (IMOQ_STORY_SAVES), as folders.

Under WSL, --windows runs the Windows build (imoq.exe in D:\\Claude\\imoq_superrom by default, with
its base.zip, work folder runner\\) on the Windows desktop: WSL's NAT networking keeps Windows'
127.0.0.1 from Linux, so the driver then runs with Windows' python.exe, as pcsx2_test.py does.

usage (from the repository):
  tools/runner/port_test.py --test desktop
  tools/runner/port_test.py --test field --words 0,13,26
  tools/runner/port_test.py --test story --from 1 --to 3
  tools/runner/port_test.py --test story --resume --from 4 --to 10
  tools/runner/port_test.py --test story --side 50,51

Everything after the port's own options goes to pcsx2_test.py as it is (see its --help).
"""
import argparse
import json
import os
import shutil
import signal
import socket
import subprocess
import threading
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DRIVER = HERE / 'pcsx2_test.py'
STORY_SAVES = Path(os.environ.get('IMOQ_STORY_SAVES', ROOT / 'build' / 'story-saves'))
TEST_SAVE_DIR = 'BASLUS-20564IMOQTEST'  # (game/src/source/mcard.cpp kTestSaveDir)
PINE_PORT = 28011  # (pcsx2_test.py's)

# port/game/test_hook.cpp
HOOK_VA = 0x00100000
PAD_VA = 0x00100800
SAVE_CELL_VA = 0x00100C00  # the saveData pointer: holds SAVE_VA
SAVE_VA = 0x01000000


def default_exe():
    name = 'imoq.exe' if os.name == 'nt' else 'imoq'
    return ROOT / 'build' / ('sr-windows' if os.name == 'nt' else 'sr-linux') / name


WINDOWS_DIR = Path('/mnt/d/Claude/imoq_superrom')


def winpath(p):
    return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()


def pine_up(timeout, windows=False):
    """Wait until something answers on the PINE port (on Windows' side: through python.exe)."""
    end = time.time() + timeout
    while time.time() < end:
        if windows:
            probe = subprocess.run(['python.exe', winpath(DRIVER), '--pine-probe'], capture_output=True)
            if probe.returncode == 0:
                return True
        else:
            try:
                socket.create_connection(('127.0.0.1', PINE_PORT), timeout=1).close()
                return True
            except OSError:
                pass
        time.sleep(0.5)
    return False


# ---------------------------------------------------------------- story saves (folders)

def is_side_group(group):
    return group % 100 >= 50  # each volume's sub events (sidequests) are groups 50-99 of its hundred


def save_path(group):
    volume = 1 + min(group // 100, 3)
    return STORY_SAVES / (f'vol{volume}_g{group}' if group >= 100 else f'vol1_g{group:02d}')


def save_contents(group):
    try:
        return json.loads(save_path(group).with_suffix('.json').read_text())
    except (OSError, ValueError):
        return None


def keep_save(group, card, contents):
    src = card / TEST_SAVE_DIR
    if not src.is_dir():
        print(f'  no {TEST_SAVE_DIR} on the card after G{group}')
        return False
    dst = save_path(group)
    if dst.exists():
        shutil.rmtree(dst)
    STORY_SAVES.mkdir(parents=True, exist_ok=True)
    shutil.copytree(src, dst)
    dst.with_suffix('.json').write_text(json.dumps(contents))
    print(f'  kept the G{group} save as {dst}', flush=True)
    return True


def restore_save(group, card):
    dst = card / TEST_SAVE_DIR
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(save_path(group), dst)


def latest_main_save_before(first):
    for g in range(first - 1, 0, -1):
        if not is_side_group(g) and save_path(g).is_dir():
            return g
    return None


def furthest_save_from(start):
    best = None
    for group in range(start, 400):
        c = save_contents(group)
        if c and save_path(group).is_dir() and c['main'] >= start:
            key = (c['main'], len(c['side']))
            if best is None or key > best[0]:
                best = (key, group)
    return best and best[1]


def side_resume_point(groups, start):
    for i in range(len(groups) - 1, -1, -1):
        c = save_contents(groups[i])
        if c and save_path(groups[i]).is_dir() and c['main'] >= start and set(groups[:i + 1]) <= set(c['side']):
            return i
    return -1


# ---------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--windows', action='store_true', help='under WSL: run the Windows build on the Windows desktop')
    ap.add_argument('--exe', type=Path, help='the port (default: build/sr-linux/imoq; with --windows D:\\Claude\\imoq_superrom\\imoq.exe)')
    ap.add_argument('--base', type=Path, help='its base.zip ($IMOQ_BASE; default build/sr-base/base.zip, or the exe\'s folder\'s)')
    ap.add_argument('--work', type=Path, help='working folder: memcard/, imoq.ini (default build/runner, or runner\\ beside the exe)')
    ap.add_argument('--card', type=Path, help='copy this memory card folder in first (for --load)')
    ap.add_argument('--headless', action='store_true', help='no window, no sound')
    ap.add_argument('--debug-mode', choices=('on', 'off', 'auto'), default='auto',
                    help="the decomp's debug mode (no party damage ...): auto is on for story and drain runs")
    ap.add_argument('--keep', action='store_true', help='leave the game running at the end')
    ap.add_argument('--game-args', default='', help='more arguments for the game')
    ap.add_argument('--test', default='desktop')
    ap.add_argument('--load')
    ap.add_argument('--from', dest='first', type=int, default=1)
    ap.add_argument('--to', dest='last', type=int, default=317)
    ap.add_argument('--resume', action='store_true')
    ap.add_argument('--from-save', type=int)
    ap.add_argument('--side')
    ap.add_argument('--stop-after-gate', action='store_true')
    args, rest = ap.parse_known_args()
    if args.windows:
        args.exe = args.exe or WINDOWS_DIR / 'imoq.exe'
        args.base = args.base or args.exe.parent / 'base.zip'
        args.work = args.work or args.exe.parent / 'runner'
    else:
        args.exe = args.exe or default_exe()
        args.base = args.base or Path(os.environ.get('IMOQ_BASE', ROOT / 'build' / 'sr-base' / 'base.zip'))
        args.work = args.work or ROOT / 'build' / 'runner'

    if not args.exe.exists():
        raise SystemExit(f'{args.exe} not found (build it, or --exe)')
    if not args.base.exists():
        raise SystemExit(f'{args.base} not found (--base or $IMOQ_BASE)')
    if pine_up(0.5, args.windows):
        raise SystemExit(f'something already serves PINE on port {PINE_PORT} (another game or PCSX2); close it first')

    work = args.work.resolve()
    card = work / 'memcard'
    card.mkdir(parents=True, exist_ok=True)
    if args.card:
        shutil.copytree(args.card, card, dirs_exist_ok=True)

    # Story starting points (pcsx2_test.py's linux_main, with saves as folders)
    contents = {'main': 0, 'side': []}
    driver = ['--test', args.test]
    first, load = args.first, args.load
    if args.test == 'story':
        sys.path.insert(0, str(HERE))
        if args.side:
            import story_side
            groups = story_side.with_prerequisites([int(g) for g in args.side.split(',') if g.strip()])
            start = story_side.start_group(groups)
            done = side_resume_point(groups[:-1] if args.stop_after_gate else groups, start)
            if done >= 0:
                restore_save(groups[done], card)
                contents = save_contents(groups[done])
                groups = groups[done + 1:]
                if not groups:
                    raise SystemExit('every sidequest in the list is already in a kept save')
            else:
                from_group = start if save_path(start).is_dir() else furthest_save_from(start)
                if from_group is None:
                    raise SystemExit(f'no kept save from G{start} on in {STORY_SAVES} to start the sidequests from')
                restore_save(from_group, card)
                contents = save_contents(from_group) or {'main': from_group, 'side': []}
            print(f"  sidequests {groups} from a save holding G{contents['main']} and {contents['side']}")
            driver += ['--side', ','.join(map(str, groups))]
            load = '4:1'
        elif args.from_save:
            if not save_path(args.from_save).is_dir():
                raise SystemExit(f'no kept G{args.from_save} save in {STORY_SAVES}')
            restore_save(args.from_save, card)
            contents = save_contents(args.from_save) or {'main': args.from_save, 'side': []}
            first, load = contents['main'], '4:1'
        elif args.resume:
            group = latest_main_save_before(args.first)
            if group is None:
                raise SystemExit(f'no kept save from before G{args.first} in {STORY_SAVES}')
            restore_save(group, card)
            contents = save_contents(group) or {'main': group, 'side': []}
            print(f'  resuming from the G{group} save')
            first, load = group + 1, '4:1'
        driver += ['--from', str(first), '--to', str(args.last)]
    driver += ['--load', load] if load else []
    driver += ['--stop-after-gate'] if args.stop_after_gate else []
    driver += rest

    debug = args.debug_mode == 'on' or (args.debug_mode == 'auto' and args.test in ('story', 'drain'))
    base = winpath(args.base.resolve()) if args.windows else str(args.base.resolve())
    game = [str(args.exe), '--base', base, '--no-mods', '--test-hook', str(PINE_PORT)]
    game += ['--debug-mode'] if debug else []
    game += args.game_args.split()
    env = dict(os.environ) if args.windows else dict(os.environ, IMOQ_MEMCARD=str(card))  # (Windows: memcard\\ in its folder)
    if args.headless:
        env.update(SDL_VIDEO_DRIVER='offscreen', SDL_AUDIO_DRIVER='dummy')
        env.pop('DISPLAY', None)
        env.pop('WAYLAND_DISPLAY', None)
    out = open(work / 'game.txt', 'w')
    proc = subprocess.Popen(game, cwd=work, env=env, stdout=out, stderr=subprocess.STDOUT)
    print(f'  the game started (pid {proc.pid}){" with debug mode" if debug else ""}', flush=True)
    if not pine_up(60, args.windows):
        print('  the game did not open the test hook')
        proc.kill()
        return 1

    python = ['python.exe', '-u', winpath(DRIVER)] if args.windows else [sys.executable, '-u', str(DRIVER)]
    cmd = python + ['--pine', '--hook', hex(HOOK_VA), '--pad', hex(PAD_VA),
           '--entry', hex(SAVE_CELL_VA), '--entry-word', hex(SAVE_VA), '--save-data', hex(SAVE_CELL_VA)] + driver
    drv = subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True)

    def watch():
        # The driver waits out its timeouts for a game that is gone: stop it once the game exits
        proc.wait()
        if drv.poll() is None:
            drv.terminate()
    threading.Thread(target=watch, daemon=True).start()
    rc_save = 0
    for line in drv.stdout:
        if line.startswith('SAVED '):
            group = int(line.split()[1])
            if is_side_group(group):
                contents['side'] = sorted(set(contents['side']) | {group})
            else:
                contents['main'] = group
            if not keep_save(group, card, contents):
                rc_save = 1
            continue
        print(line, end='', flush=True)
    rc = drv.wait() or rc_save
    if proc.poll() is not None:
        print(f'  the game exited ({proc.returncode}) during the run; see {work / "game.txt"}')
        log = args.exe.parent / 'imoq.log'
        try:
            crash = [l for l in log.read_text(errors='replace').splitlines() if l.startswith('[crash]')]
        except OSError:
            crash = []
        for line in crash[:16]:
            print(f'  {line}')
        rc = rc or 1
    elif not args.keep:
        proc.send_signal(signal.SIGTERM if os.name != 'nt' else signal.CTRL_BREAK_EVENT)
        try:
            proc.wait(15)
        except subprocess.TimeoutExpired:
            proc.kill()
    print('PASS' if rc == 0 else 'FAIL')
    return rc


if __name__ == '__main__':
    sys.exit(main())
