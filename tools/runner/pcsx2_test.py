#!/usr/bin/env python3
"""Boot build/IMOQ.iso in PCSX2 and run scripted checks through the game's test hook.

The game exposes `ccTestHook` (include/source/testhook.h). This script finds it in the ELF, launches
PCSX2, arms the hook over PINE so the game boots straight into a new game (no title menus, no
name entry), waits on the scene the game reports instead of fixed timings, and then runs commands.

usage:
  tools/runner/pcsx2_test.py [--pcsx2 PATH] [--test desktop|saveext] [--keep]

PCSX2 must have PINE enabled (Settings > Advanced > PINE, slot 28011) and a formatted memory card in
port 1 for the saveext test. --pcsx2 defaults to $PCSX2_EXE. The runner refuses to start while another
emulator serves PINE on that port, and closes only the PCSX2 process it started. Tests that save
write only slot 1 of the test-only save directory (BASLUS-20564IMOQTEST), never a player save.

Before closing the emulator the runner waits until its memory card folder (as the emulator's log
reports it, or $PCSX2_MEMCARDS) has been quiet for a few seconds. When that cannot be confirmed
the test fails and the emulator is left running so its card writes can finish.

Under WSL the PINE socket on Windows' 127.0.0.1 is not reachable from Linux, so the Linux side
resolves symbols and launches the emulator, then re-runs this file with Windows python.exe for the
PINE part ("--pine" mode).
"""
import argparse
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / 'IMOQ_Decomp'
ELF = ROOT / 'build' / 'IMOQ_full.elf'
ISO = ROOT / 'build' / 'IMOQ.iso'
NM = ROOT / 'tools/toolchain/ps2dev/ps2dev/ee/bin/mips64r5900el-ps2-elf-nm'
LOG = ROOT / 'build' / 'pcsx2_test.log'
PINE_PORT = 28011
MYMC = ROOT / '.venv' / 'bin' / 'mymcplus'
TEST_SAVE_DIR = 'BASLUS-20564IMOQTEST'  # include/source/mcard.cpp kTestSaveDir
# --test story keeps the save made after each group here (vol1_gNN.psu) as a starting point
STORY_SAVES = Path(os.environ.get('IMOQ_STORY_SAVES', Path.home() / '.local/share/imoq/story_saves'))

# Must match game/include/source/testhook.h. The Super-ROM walkthrough has its own driver.
MAGIC = 0x54534554
HOOK_FIELDS = ('magic', 'boot', 'bootSlot', 'bootVolume', 'scene', 'frames', 'desktopIdle', 'playerReady', 'sceneSerial', 'desktopLaunch', 'toppageMode', 'toppageCursor', 'bbsReady', 'padOk', 'padCancel', 'menuId', 'menuSelect', 'menuPage', 'bookOpen', 'heapUsed', 'overlayReleases', 'overlayFreed', 'testSaveDir', 'playStreams', 'bootVoice', 'cardPort', 'padTap', 'trackAllocs', 'allocCycle', 'allocOverflow',
               *[f'censusCaller{i}' for i in range(8)], *[f'censusCount{i}' for i in range(8)], *[f'censusBytes{i}' for i in range(8)], 'command', 'arg', 'result', 'seq', 'dtMenuId', 'volume', 'erosion')
BOOT_NEW_GAME = 1
BOOT_LOAD_SLOT = 2
CMD_SAVE_EXT_CHECK = 3
CMD_WARP = 4
CMD_ENTER_WORLD = 5
CMD_ENTER_DUNGEON = 6
CMD_GOTO_ROOM = 7
CMD_CHECK_FLOOR = 8
CMD_GIVE_ITEM = 9
CMD_OPEN_MENU = 10
CMD_LOG_OUT = 11
CMD_SAVE_FORMAT_CHECK = 12
CMD_ALLOC_CENSUS = 14
CMD_DATA_DRAIN = 15
CMD_GOTO_PORTAL = 16
CMD_ATTACK = 25
MENU_IDLE = (0xFFFFFFFF, 92)  # no menu (-1, read unsigned), or kMenuIdle
MENU_DATA_DRAIN = 66
SCENES = {2: 'demo', 3: 'desktop', 4: 'top page', 5: 'log in', 6: 'The World'}
SAVE_EXT_ERRORS = {
    -1: 'no save directory on the memory card',
    -2: 'slot write failed',
    -3: 'extension not cleared before reload',
    -4: 'slot read failed',
    -5: 'extension keyword lost',
    -6: 'extension event bit lost',
    -7: 'extension storage slot lost',
    -8: 'extension enemy record lost',
    -9: 'extension event word or status lost',
    -10: 'extension table value lost',
    -11: 'key item count lost',
    -12: 'trade count lost',
    -13: 'test save directory unavailable (saving checks need --test saveext)',
    -14: 'event step past 126 lost',
    -15: 'BBS read states of long threads collide',
    -16: 'extension round trip failed',
    -18: 'extension in another format version accepted',
    -19: 'oversized extension accepted',
    -22: 'unreadable extension loaded',
    -23: 'failed load changed the game',
}
LOG_ALARMS = ('TLB Miss', 'truncated', 'Unhandled', 'ccHalt')


# ---------------------------------------------------------------- Linux side

def elf_symbols():
    out = subprocess.run([str(NM), str(ELF)], capture_output=True, text=True, check=True).stdout
    syms = {}
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    return syms


def elf_entry_word():
    """Entry point address and the instruction word stored there, to detect when the ELF is loaded."""
    data = ELF.read_bytes()
    entry, phoff = struct.unpack_from('<II', data, 24)[0], struct.unpack_from('<I', data, 28)[0]
    phentsize, phnum = struct.unpack_from('<HH', data, 42)
    for i in range(phnum):
        ptype, off, vaddr, _, filesz = struct.unpack_from('<IIIII', data, phoff + i * phentsize)
        if ptype == 1 and vaddr <= entry < vaddr + filesz:
            return entry, struct.unpack_from('<I', data, off + entry - vaddr)[0]
    raise SystemExit('entry point not in a loadable segment')


def winpath(p):
    return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True, check=True).stdout.strip()


def screenshot(out):
    """Capture the Windows screen (the emulator window must be visible) to a PNG."""
    out = out.resolve()
    out.parent.mkdir(parents=True, exist_ok=True)
    script = ('Add-Type -AssemblyName System.Windows.Forms,System.Drawing;'
              '$b=[System.Windows.Forms.Screen]::PrimaryScreen.Bounds;'
              '$bmp=New-Object System.Drawing.Bitmap $b.Width,$b.Height;'
              '[System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen($b.Location,[System.Drawing.Point]::Empty,$b.Size);'
              f"$bmp.Save('{winpath(out.parent)}\\{out.name}')")
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', script], check=False)


def powershell(script):
    return subprocess.run(['powershell.exe', '-NoProfile', '-Command', script], capture_output=True, text=True)


def ps_quote(text):
    return "'" + text.replace("'", "''") + "'"


def launch(exe, arguments):
    """Start the emulator and return its Windows process ID, so only that process is closed later."""
    # Start-Process joins an argument array without quoting it, so pass one command line quoted
    # with the Windows rules (paths may contain spaces)
    command_line = subprocess.list2cmdline(arguments)
    result = powershell(f'(Start-Process -FilePath {ps_quote(winpath(exe))} -WorkingDirectory {ps_quote(winpath(exe.parent))} '
                        f'-ArgumentList {ps_quote(command_line)} -PassThru).Id')
    try:
        return int(result.stdout.strip().splitlines()[-1])
    except (ValueError, IndexError):
        raise SystemExit(f'could not start {exe}: {result.stderr.strip()}')


def memcard_dir(log=LOG):
    """The memory card folder of the emulator this run launched: $PCSX2_MEMCARDS when set, otherwise
    the folder the emulator's log reports (portable installs use their own). None when unknown."""
    if os.environ.get('PCSX2_MEMCARDS'):
        return Path(os.environ['PCSX2_MEMCARDS'])
    if not log.exists():
        return None
    for line in log.read_text(errors='replace').splitlines():
        _, sep, folder = line.partition('MemoryCards Directory:')
        if sep and folder.strip():
            return Path(subprocess.run(['wslpath', '-u', folder.strip()], capture_output=True, text=True).stdout.strip())
    return None


def memcard_dir_from_settings(exe):
    """The memory card folder from the emulator's settings: [Folders] MemoryCards in inis/PCSX2.ini
    under its data folder (beside the exe for a portable install, else Documents/PCSX2)."""
    if any((exe.parent / name).exists() for name in ('portable.ini', 'portable.txt')):
        base = exe.parent
    else:
        docs = powershell("[Environment]::GetFolderPath('MyDocuments')").stdout.strip()
        if not docs:
            return None
        base = Path(subprocess.run(['wslpath', '-u', docs], capture_output=True, text=True).stdout.strip()) / 'PCSX2'
    ini = base / 'inis' / 'PCSX2.ini'
    folder = 'memcards'
    if ini.exists():
        section = None
        for line in ini.read_text(errors='replace').splitlines():
            line = line.strip()
            if line.startswith('['):
                section = line
            elif section == '[Folders]' and line.partition('=')[0].strip() == 'MemoryCards':
                folder = line.partition('=')[2].strip()
    if ':' in folder:  # an absolute Windows path
        return Path(subprocess.run(['wslpath', '-u', folder], capture_output=True, text=True).stdout.strip())
    return base / folder


def wait_for_card_flush(folder, quiet=5, limit=90):
    """PCSX2 writes memory card files to disk some seconds after the game saves. Wait until no card
    file has changed or appeared for `quiet` seconds, counting only from when this wait started, so
    a write that has not begun yet is still waited for. Returns False when that is not established."""
    if not folder or not folder.is_dir():
        print('  memory card folder unknown or missing; set PCSX2_MEMCARDS')
        return False
    start = time.time()
    last_change = start
    seen = None
    while time.time() - start < limit:
        stamps = {f.name: (f.stat().st_mtime, f.stat().st_size) for f in folder.iterdir() if f.is_file()}
        if seen is not None and stamps != seen:
            last_change = time.time()
        seen = stamps
        if time.time() - last_change >= quiet:
            return True
        time.sleep(0.25)
    print(f'  memory card files still changing after {limit}s')
    return False


def side_groups(text):
    return [int(g) for g in text.split(',') if g.strip()]


def story_save_path(group):
    # Vol. 2 main events are groups 100-116, Vol. 3's 200-219, Vol. 4's 300-317
    volume = 1 + min(group // 100, 3)
    return STORY_SAVES / (f'vol{volume}_g{group}.psu' if group >= 100 else f'vol1_g{group:02d}.psu')


def save_contents_path(group):
    return story_save_path(group).with_suffix('.json')


def save_contents(group):
    """What a kept save holds: {'main': the last main group, 'side': the sidequests done}, or None
    for a save kept before contents were recorded."""
    try:
        return json.loads(save_contents_path(group).read_text())
    except (OSError, ValueError):
        return None


def keep_story_save(group, card, contents):
    """Copy the test save directory, just written after `group`, off the card as that group's save,
    with a note of what it holds (`contents`, see save_contents)."""
    if not wait_for_card_flush(card.parent):
        return False
    STORY_SAVES.mkdir(parents=True, exist_ok=True)
    out = subprocess.run([str(MYMC), str(card), 'export', '-f', '-o', str(story_save_path(group)), TEST_SAVE_DIR],
                         capture_output=True, text=True)
    if out.returncode != 0:
        print(f'  could not export the G{group} save: {out.stderr.strip()}')
        return False
    save_contents_path(group).write_text(json.dumps(contents))
    print(f'  kept the G{group} save as {story_save_path(group)}', flush=True)
    return True


def side_resume_point(groups, start):
    """The furthest sidequest in `groups` whose kept save already holds it and every one before it
    in the list, on top of at least main group `start`; returns its index, or -1 for none."""
    for i in range(len(groups) - 1, -1, -1):
        contents = save_contents(groups[i])
        if (contents and story_save_path(groups[i]).exists() and contents['main'] >= start
                and set(groups[:i + 1]) <= set(contents['side'])):
            return i
    return -1


def furthest_save_from(start):
    """The kept save furthest along from main group `start` on (the most main groups, then the most
    sidequests): for sidequests opening after a group that kept no save of its own (G201 completes
    inside G200). None when there is none."""
    best = None
    for group in range(start, 400):
        contents = save_contents(group)
        if contents and story_save_path(group).exists() and contents['main'] >= start:
            key = (contents['main'], len(contents['side']))
            if best is None or key > best[0]:
                best = (key, group)
    return best and best[1]


def is_side_group(group):
    # Each volume's sub events (sidequests) are groups 50-99 of its hundred
    return group % 100 >= 50


def restore_story_save(first, card, exact=False):
    """Put the latest kept main-story save from before group `first` (with exact, the save of group
    `first` itself) into the card's test save directory. Returns its group, or None when there is
    none. Sidequest saves are never picked for a main-story resume."""
    if exact:
        saved = [first] if story_save_path(first).exists() else []
    else:
        saved = [g for g in range(first - 1, 0, -1) if not is_side_group(g) and story_save_path(g).exists()]
    if not saved:
        return None
    out = subprocess.run([str(MYMC), str(card), 'delete', TEST_SAVE_DIR], capture_output=True, text=True)
    if out.returncode != 0 and 'Permission denied' in out.stderr:
        raise SystemExit(f'{card} is locked (another emulator has it open?): {out.stderr.strip()}')
    out = subprocess.run([str(MYMC), str(card), 'import', str(story_save_path(saved[0]))], capture_output=True, text=True)
    if out.returncode != 0:
        raise SystemExit(f'could not import {story_save_path(saved[0])}: {out.stderr.strip()}')
    return saved[0]


def close(pid, grace=30):
    """Ask the emulator started by this run to close; force-stop only that process if it does not.
    Returns True only when it closed by itself and is confirmed gone."""
    result = powershell(f'$p = Get-Process -Id {pid} -ErrorAction SilentlyContinue; if ($p) {{ [void]$p.CloseMainWindow(); '
                        f'if (-not $p.WaitForExit({grace * 1000})) {{ Stop-Process -Id {pid} -Force; "forced" }} }}; '
                        f'if (Get-Process -Id {pid} -ErrorAction SilentlyContinue) {{ "alive" }} else {{ "exited" }}')
    return close_succeeded(pid, grace, result.returncode, result.stdout)


def close_succeeded(pid, grace, returncode, stdout):
    lines = stdout.split()
    if 'forced' in lines:
        print(f'  PCSX2 did not close within {grace}s and was stopped')
        return False
    if returncode != 0 or not lines or lines[-1] != 'exited':
        print(f'  could not confirm PCSX2 (pid {pid}) closed')
        return False
    return True


def shut_down(pid):
    """Waits for card writes, then closes the emulator. A test only passes when its card writes are
    known to be on disk and the emulator closed by itself. When the writes cannot be confirmed the
    emulator is left running, since closing it could cut a write short."""
    if not wait_for_card_flush(memcard_dir()):
        print(f'  leaving PCSX2 (pid {pid}) running; close it once its memory card is saved')
        return False
    return close(pid)


def linux_main(args):
    exe = args.pcsx2 or os.environ.get('PCSX2_EXE')
    if not exe:
        raise SystemExit('set --pcsx2 or PCSX2_EXE to pcsx2-qt.exe')
    exe = Path(exe)
    if not os.environ.get('PCSX2_MEMCARDS') and not args.log:
        # Without a log, the card folder comes from the emulator's settings
        folder = memcard_dir_from_settings(exe)
        if folder:
            os.environ['PCSX2_MEMCARDS'] = str(folder)
    if args.load:
        load_target(args.load)
    syms = elf_symbols()
    hook = syms.get('ccTestHook')
    pad = syms.get('ccPadInject')
    if hook is None or pad is None:
        raise SystemExit('This ELF lacks the legacy test hooks. For IMOQ use IMOQ_Decomp/tools/walkthrough/run.py with a --walkthrough build.')
    entry, word = elf_entry_word()

    py = shutil.which('python.exe')
    if not py:
        raise SystemExit('python.exe (Windows Python) not found on PATH')
    # The driver talks to whichever emulator holds the PINE port; never borrow someone else's session
    probe = subprocess.run([py, winpath(Path(__file__).resolve()), '--pine-probe'], capture_output=True, text=True)
    if probe.returncode == 0:
        raise SystemExit(f'Another emulator is already serving PINE on port {PINE_PORT}; close it before running tests')
    card = None
    contents = {'main': 0, 'side': []}  # what the next kept save holds (a new game: nothing yet)
    if args.test == 'story':
        folder = memcard_dir()
        if not folder:
            raise SystemExit('memory card folder unknown; set PCSX2_MEMCARDS')
        card = folder / f'Mcd00{args.port}.ps2'
        if args.side:
            # Sidequests start from the save of the main group they first open after, or pick up
            # from the save of the last one in the list already done (a failed run's progress)
            sys.path.insert(0, str(Path(__file__).resolve().parent))
            import story_side
            groups = story_side.with_prerequisites(side_groups(args.side))
            if groups != side_groups(args.side):
                print(f'  sidequests with their prerequisites: {groups}')
            args.side = ','.join(map(str, groups))
            start = story_side.start_group(groups)
            # A run stopped early (--stop-after-gate) is for watching its last sidequest: replay it
            done = side_resume_point(groups[:-1] if args.stop_after_gate else groups, start)
            if done >= 0:
                restore_story_save(groups[done], card, exact=True)
                contents = save_contents(groups[done])
                print(f'  picking up the sidequests after S{groups[done]} (its save holds {contents["side"]})')
                args.side = ','.join(map(str, groups[done + 1:]))
                if not args.side:
                    raise SystemExit('every sidequest in the list is already in a kept save')
            elif story_save_path(start).exists():
                restore_story_save(start, card, exact=True)
                contents = save_contents(start) or {'main': start, 'side': []}
                print(f'  starting the sidequests from the G{start} save')
            else:
                later = furthest_save_from(start)
                if later is None:
                    raise SystemExit(f'no kept save from G{start} on in {STORY_SAVES} to start the sidequests from')
                restore_story_save(later, card, exact=True)
                contents = save_contents(later)
                print(f'  no G{start} save: starting the sidequests from the G{later} save (it holds G{contents["main"]} '
                      f'and sidequests {contents["side"]})')
            args.load = '4:1'
        elif args.from_save:
            # Any kept save, sidequest ones too: the main chain runs on from the main group it holds
            if restore_story_save(args.from_save, card, exact=True) is None:
                raise SystemExit(f'no kept G{args.from_save} save in {STORY_SAVES}')
            contents = save_contents(args.from_save) or {'main': args.from_save, 'side': []}
            print(f'  running on from the G{args.from_save} save (it holds G{contents["main"]} and sidequests {contents["side"]})')
            # From its own main group: already complete, so only the sidequests opening after it run
            args.first, args.load = contents['main'], '4:1'
        elif args.resume:
            group = restore_story_save(args.first, card)
            if group is None:
                raise SystemExit(f'no kept save from before G{args.first} in {STORY_SAVES}')
            contents = save_contents(group) or {'main': group, 'side': []}
            print(f'  resuming from the G{group} save')
            args.first, args.load = group + 1, '4:1'
    LOG.unlink(missing_ok=True)
    log_args = ['-logfile', winpath(LOG)] if args.log else []
    pid = launch(exe, ['-batch', '-fastboot', '-nofullscreen'] + log_args + ['--', winpath(ISO)])
    print(f'  PCSX2 started (pid {pid})', flush=True)

    cmd = [py, '-u', winpath(Path(__file__).resolve()), '--pine', '--hook', hex(hook), '--pad', hex(pad), '--entry', hex(entry), '--entry-word', hex(word),
           '--test', args.test, '--timeout', str(args.timeout), '--words', args.words, '--cycles', str(args.cycles)] + (['--load', args.load] if args.load else [])
    cmd += (['--play-streams'] if args.play_streams else []) + (['--voice', args.voice] if args.voice else []) + ['--port', str(args.port)]
    cmd += ['--save-data', hex(syms['saveData']), '--from', str(args.first), '--to', str(args.last)]
    cmd += ['--test-card'] if args.test_card else []
    cmd += ['--require-drain'] if args.require_drain else []
    cmd += ['--jump'] if args.jump else []
    cmd += ['--side', args.side] if args.side else []
    cmd += ['--with-side'] if args.with_side else []
    cmd += ['--stop-after-gate'] if args.stop_after_gate else []
    cmd += ['--town', str(args.town)] if args.town is not None else []
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True)
    rc_save = 0
    for line in proc.stdout:
        if line.startswith('SAVED '):
            group = int(line.split()[1])
            if is_side_group(group):
                contents['side'] = sorted(set(contents['side']) | {group})
            else:
                contents['main'] = group
            if not keep_story_save(group, card, contents):
                rc_save = 1
            continue
        if line.startswith('ALLOC '):
            _, addr, count, size = line.split()
            where = subprocess.run([str(NM).replace('-nm', '-addr2line'), '-f', '-C', '-e', str(ELF), addr],
                                   capture_output=True, text=True).stdout.split('\n')[0]
            line = f'  live: {size} bytes in {count} blocks from {where} ({addr})\n'
        print(line, end='', flush=True)
    rc = proc.wait() or rc_save
    if args.shot:
        screenshot(Path(args.shot))

    alarms = [l.rstrip() for l in LOG.read_text(errors='replace').splitlines() if any(a in l for a in LOG_ALARMS)] if LOG.exists() else []
    for line in alarms[:20]:
        print('log:', line)
    if alarms:
        rc = rc or 1
    if not args.keep:
        if not shut_down(pid):
            rc = rc or 1
    print('PASS' if rc == 0 else 'FAIL')
    return rc


# ---------------------------------------------------------------- PINE side (Windows python)

def recv_exact(sock, n):
    """Read exactly n bytes; a closed connection raises so callers' timeouts apply."""
    data = b''
    while len(data) < n:
        chunk = sock.recv(n - len(data))
        if not chunk:
            raise ConnectionError('PINE connection closed mid-response')
        data += chunk
    return data


# One connection for the whole run: PCSX2 serves PINE requests between frames, and a new connection
# per read (thousands a minute while a runner polls) slows the emulator down
_pine_sock = None


def pine(op, payload=b''):
    global _pine_sock
    msg = struct.pack('<B', op) + payload
    try:
        if _pine_sock is None:
            _pine_sock = socket.create_connection(('127.0.0.1', PINE_PORT), timeout=5)
        _pine_sock.sendall(struct.pack('<I', len(msg) + 4) + msg)
        size = struct.unpack('<I', recv_exact(_pine_sock, 4))[0]
        if size < 5:
            raise ConnectionError(f'PINE reply too short ({size} bytes)')
        body = recv_exact(_pine_sock, size - 4)
    except OSError:
        if _pine_sock is not None:
            _pine_sock.close()
            _pine_sock = None
        raise
    if body[0] != 0:
        raise OSError(f'PINE error {body[0]}')
    return body[1:]


def r32(addr):
    return struct.unpack('<I', pine(2, struct.pack('<I', addr)))[0]


def w32(addr, value):
    pine(6, struct.pack('<II', addr, value & 0xFFFFFFFF))


class Hook:
    def __init__(self, base, pointer_size=4):
        self.address = {}
        self.pointer_size = pointer_size
        for field in HOOK_FIELDS:
            self.address[field] = base
            base += pointer_size if field.startswith('censusCaller') else 4

    def __getitem__(self, field):
        address = self.address[field]
        if self.pointer_size == 8 and field.startswith('censusCaller'):
            return struct.unpack('<Q', pine(3, struct.pack('<I', address)))[0]
        v = r32(address)
        return v - (1 << 32) if field == 'result' and v & 0x80000000 else v

    def __setitem__(self, field, value):
        w32(self.address[field], value)


def wait(desc, cond, timeout, hook=None):
    """Poll cond() until true. With a hook, fail early when the game's frame counter stops."""
    start = time.time()
    last_frames, last_change = None, time.time()
    while time.time() - start < timeout:
        try:
            if cond():
                if desc:
                    print(f'  {desc}: {time.time() - start:.1f}s')
                return True
            if hook is not None:
                f = hook['frames']
                if f != last_frames:
                    last_frames, last_change = f, time.time()
                elif last_frames and time.time() - last_change > 15:
                    print(f'  {desc}: game stopped advancing at frame {f} (scene {hook["scene"]})')
                    return False
        except OSError:
            pass  # PINE not up yet, or emulator busy
        time.sleep(0.1)
    if desc:
        print(f'  {desc}: timed out after {timeout}s')
    return False


def load_target(spec):
    """Parse --load VOL:SLOT (volume 1-4, slot 1-12) into (volume, slot)."""
    try:
        vol, slot = (int(x) for x in spec.split(':'))
    except ValueError:
        raise SystemExit(f'--load {spec}: expected VOL:SLOT')
    if not 1 <= vol <= 4 or not 1 <= slot <= 12:
        raise SystemExit(f'--load {spec}: volume must be 1-4 and slot 1-12')
    return vol, slot


def pine_main(args):
    hook = Hook(int(args.hook, 16), args.pointer_size)
    entry, word = int(args.entry, 16), int(args.entry_word, 16)

    if not wait('PINE connected', lambda: pine(15) is not None, 60):
        return 1
    if not wait('ELF loaded', lambda: r32(entry) == word, 60):
        return 1

    # crt0 clears .bss after the load, so keep arming until the scene loop has reported a scene
    def arm():
        hook['magic'] = MAGIC
        hook['playStreams'] = int(args.play_streams)
        hook['bootVoice'] = {'ja': 1, 'en': 2}.get(args.voice, 0)
        hook['cardPort'] = args.port - 1
        # Story runs save after each group, and resume by loading volume 4 slot 1: the test-only directory
        hook['testSaveDir'] = int(args.test == 'story' or args.test_card)
        if args.load:
            vol, slot = load_target(args.load)
            hook['bootVolume'] = vol
            hook['bootSlot'] = slot - 1
            hook['boot'] = BOOT_LOAD_SLOT
        else:
            hook['boot'] = BOOT_NEW_GAME
        return hook['scene'] != 0 and hook['magic'] == MAGIC
    if not wait('hook armed', arm, 60):
        return 1
    # A new game ends at the desktop; a loaded save resumes at the desktop or in The World
    if not wait('desktop or The World', lambda: hook['scene'] in (3, 6) or (args.load and hook['boot'] == 0), args.timeout, hook):
        print(f'  last scene: {SCENES.get(hook["scene"], hook["scene"])}')
        return 1
    if args.load and hook['boot'] == 0:
        print(f'  could not load save {args.load}')
        return 1
    if hook['scene'] == 3 and not wait('desktop idle', lambda: hook['desktopIdle'] == 1, args.timeout, hook):
        print(f'  scene {SCENES.get(hook["scene"], hook["scene"])}, frame {hook["frames"]}')
        return 1
    in_world = hook['scene'] == 6

    if args.test == 'story':
        # Chain the story scenarios (tools/story_vol1.py to story_vol4.py); each must set its event
        # group's complete flag
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import story_vol1
        import story_vol4
        ctx = {'hook': hook, 'r32': r32, 'w32': w32, 'wait': wait, 'timeout': args.timeout, 'save_data': int(args.save_data, 16),
               'play_streams': args.play_streams, 'stop_after_gate': args.stop_after_gate,
               'gate_wait': args.gate_wait}
        story = story_vol1.Story(ctx)
        if args.side:
            import story_side
            return story_side.run(story, side_groups(args.side))
        if args.jump:
            story.jump_to(args.first)
        if args.town is not None:
            story.return_to_town(args.town)
        after_group = None
        if args.with_side:
            import story_side
            after_group = story_side.after_main
        result = story_vol4.run(story, args.first, args.last, after_group)
        if not result and args.require_drain and not story.drains:
            print('  no Data Drain completed')
            return 1
        return result

    if args.test == 'floors':
        # A floor left and come back to (an mmo server closes it a minute after): from the desktop
        # into The World (--host, or --join a server with the character there), through the Chaos
        # Gate to --words and into the dungeon, B1's portals cleared, down to B2, FLOORS_AWAY
        # seconds (75) there, then back up and through B1 again. Its portals stay gone (the
        # server's log: none opens on floor 0 the second time).
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import story_vol1
        story = story_vol1.Story({'hook': hook, 'r32': r32, 'w32': w32, 'wait': wait, 'timeout': args.timeout, 'save_data': int(args.save_data, 16)})
        if hook['scene'] != 6:
            story.log_in()
        story.player_ready()
        # (IMOQ_TEST_INTO_DUNGEON: the game goes into the dungeon itself, no field fights first)
        serial = hook['sceneSerial']
        story.gate([int(w) for w in args.words.split(',')])
        story.until('into the dungeon', lambda: hook['sceneSerial'] > serial + 1 and hook['playerReady'] == 1, 120)
        story.leave_floor()
        story.take_stairs(False)
        story.floor = 1
        away = time.time() + int(os.environ.get('FLOORS_AWAY', '75'))
        while time.time() < away:
            time.sleep(1)
        story.take_stairs(True)
        story.floor = 0
        print('  back on B1')
        # FLOORS_SERVER_LOG (the hosted server's log): to each portal that opened on B1 the first
        # time; none may stand there now
        # (under --windows this driver is Windows Python: WSLENV needs FLOORS_SERVER_LOG/p)
        log = os.environ.get('FLOORS_SERVER_LOG')
        if not log or not Path(log).is_file():
            print(f'  FLOORS_SERVER_LOG ({log}) isn\'t the hosted server\'s log')
            return 1
        spots = []
        for line in Path(log).read_text(errors='replace').splitlines():
            m = re.search(r'floor 0 \(party[^:]*: a portal at (\d+),(\d+) opens', line)
            if m and (int(m[1]), int(m[2])) not in spots:
                spots.append((int(m[1]), int(m[2])))
        if not spots:
            print('  no B1 portal in the server log')
            return 1
        for x, y in spots:
            arg = x // 10 | y // 10 << 16
            end = time.time() + 60
            while True:
                story.player_ready()
                r = story.cmd('goto_spot', arg)
                if r in (1, 4):
                    time.sleep(2)  # (the room's circle has its frames to go)
                    story.player_ready()
                    r = story.cmd('goto_spot', arg)
                    break
                if r not in (2, 3) or time.time() > end:
                    print(f'  couldn\'t reach the portal at {x},{y} ({r})')
                    return 1
                time.sleep(0.5)
            print(f'  the portal at {x},{y}: {"still there" if r == 4 else "gone"}')
            if r == 4:
                return 1
        story.leave_floor()
        print('  B1 walked again')
        stay = time.time() + 30  # (anything opening late shows in the server's log)
        while time.time() < stay:
            time.sleep(1)
        return 0

    if args.test == 'bbs':
        pad = int(args.pad, 16)

        def press(mask, until, desc):
            """Hold a button until the game shows the expected state, then release it."""
            w32(pad, mask)
            ok = wait(desc, until, 10, hook)
            w32(pad, 0)
            return ok

        hook['desktopLaunch'] = 1  # The World
        if not wait('top page menu', lambda: hook['scene'] == 4 and hook['toppageMode'] == 2, args.timeout, hook):
            return 1
        while hook['toppageCursor'] != 1:
            cursor = hook['toppageCursor']
            if not press(0x4000, lambda: hook['toppageCursor'] != cursor, ''):  # down
                print('  top page cursor did not move')
                return 1
            time.sleep(0.1)  # let the release register before the next press
        if not press(hook['padOk'], lambda: hook['toppageMode'] != 2, 'BBS selected'):
            return 1
        if not wait('BBS ready', lambda: hook['bbsReady'] == 1, 30, hook):
            return 1
        return 0

    if args.test == 'saveext':
        # Saves go to the test-only directory from here on; the boot (and any --load) used the
        # player's directory
        hook['testSaveDir'] = 1
        seq = hook['seq']
        hook['command'] = CMD_SAVE_EXT_CHECK
        if not wait('save extension round trip', lambda: hook['seq'] != seq, 120):
            return 1
        result = hook['result']
        if result != 1:
            print(f'  save extension check failed: {SAVE_EXT_ERRORS.get(result, result)}')
            return 1
        print('  save extension check passed')
        seq = hook['seq']
        hook['command'] = CMD_SAVE_FORMAT_CHECK
        if not wait('save format check', lambda: hook['seq'] != seq, 120):
            return 1
        result = hook['result']
        if result != 1:
            print(f'  save format check failed: {SAVE_EXT_ERRORS.get(result, result)}')
            return 1
        print('  save format check passed')
    elif args.test in ('town', 'field', 'dungeon', 'portal', 'drain', 'relogin'):
        def run(command, arg=0):
            """Run a command that does not change the scene and return its result."""
            seq = hook['seq']
            hook['arg'] = arg
            hook['command'] = command
            if not wait('', lambda: hook['seq'] != seq, 10, hook):
                return None
            return hook['result']

        def enter(desc, command, arg=0):
            """Issue an area change and wait until the player can act in the new area."""
            serial = hook['sceneSerial']
            hook['arg'] = arg
            hook['command'] = command
            return wait(desc, lambda: hook['sceneSerial'] != serial and hook['playerReady'] == 1, args.timeout, hook)

        if not in_world and not enter('town ready', CMD_ENTER_WORLD):
            return 1
        if in_world and not wait('town ready', lambda: hook['playerReady'] == 1, args.timeout, hook):
            return 1
        if args.test == 'town':
            return 0
        if args.test == 'relogin':
            # Log out and back in; allocations are tagged with the login they were made in, so any
            # still alive from the middle logins after later ones are reported with their callers
            hook['trackAllocs'] = 1
            used = []
            for login in range(args.cycles):
                serial = hook['sceneSerial']
                hook['command'] = CMD_LOG_OUT
                if not wait('desktop', lambda: hook['sceneSerial'] != serial and hook['desktopIdle'] == 1, args.timeout, hook):
                    return 1
                frames = hook['frames']
                if not wait('', lambda: hook['frames'] > frames + 120, 30, hook):
                    print('  desktop did not settle')
                    return 1
                used.append(hook['heapUsed'])
                print(f"  logout {login + 1}: GCMN release ran {hook['overlayReleases']} times, last freed {hook['overlayFreed']} bytes")
                if login < args.cycles - 1:
                    hook['allocCycle'] = login + 1
                    if not enter('town ready', CMD_ENTER_WORLD):
                        return 1
            print('  heap in use at the desktop after each logout:', ', '.join(str(u) for u in used))
            if hook['overlayReleases'] < args.cycles or hook['overlayFreed'] <= 0:
                print('  GCMN did not release its memory before being replaced')
                return 1
            # Logins 2 .. n-2 (the first warms caches; the last has not been followed by a logout)
            first, last = 2, args.cycles - 2
            if run(CMD_ALLOC_CENSUS, first | last << 16) != 1:
                print('  allocation census failed')
                return 1
            leaked = 0
            for i in range(8):
                if hook[f'censusCaller{i}']:
                    print(f"ALLOC {hook[f'censusCaller{i}']:#x} {hook[f'censusCount{i}']} {hook[f'censusBytes{i}']}")
                    leaked += hook[f'censusBytes{i}']
            if hook['allocOverflow']:
                print('  allocation table overflowed; census incomplete')
                return 1
            if leaked:
                print(f'  {leaked} bytes allocated during logins {first}-{last} are still alive')
                return 1
            return 0
        w = [int(x) for x in args.words.split(',')]
        if not enter('field ready', CMD_WARP, w[0] | w[1] << 10 | w[2] << 20):
            return 1
        if args.test == 'portal':
            # Stand beside the nearest magic portal so it opens (enemies or an item)
            result = run(CMD_GOTO_PORTAL)
            if result != 1:
                print(f'  cannot reach a magic portal (result {result})')
                return 1
        if args.test == 'drain':
            # Drain needs a broken protect and repeated swings at the same enemy.
            started = False
            for portal in range(8):
                if run(CMD_GOTO_PORTAL) != 1:
                    break
                deadline = time.time() + 6
                while time.time() < deadline and not started:
                    if hook['playerReady'] == 1:
                        started = run(CMD_DATA_DRAIN) == 1
                        if not started:
                            run(CMD_ATTACK)
                    time.sleep(0.1)
                if started:
                    print(f'  Data Drain started at portal {portal + 1}')
                    break
            if not started:
                print('  no enemy with a broken protect found')
                return 1
            if not wait('drain menu open', lambda: hook['menuId'] == MENU_DATA_DRAIN, 10, hook):
                return 1
            last = [hook['frames'], time.time()]

            def back_or_stalled():
                if hook['frames'] != last[0]:
                    last[:] = [hook['frames'], time.time()]
                return hook['playerReady'] == 1 and hook['menuId'] in MENU_IDLE or time.time() - last[1] > 5
            if not wait('drain finished', back_or_stalled, 120, hook) or hook['playerReady'] != 1:
                print(f"  stuck: frames {hook['frames']}{' (stopped)' if time.time() - last[1] > 5 else ''}, menu {hook['menuId']} select {hook['menuSelect']}, scene {SCENES.get(hook['scene'], hook['scene'])}")
                return 1
        if args.test == 'dungeon':
            if not enter('dungeon ready', CMD_ENTER_DUNGEON):
                return 1
            # Visit further rooms on the first floor: room setup, teardown and minimap updates
            for room in (1, 2, 3):
                if not enter(f'room {room} ready', CMD_GOTO_ROOM, room):
                    return 1
                if run(CMD_CHECK_FLOOR) != 1:
                    print(f'  room {room}: no floor under the player')
                    return 1
        # Short soak in the final area to catch halts right after it loads
        frames = hook['frames']
        if not wait('1s in area', lambda: hook['frames'] > frames + 60, 30, hook):
            return 1
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pcsx2')
    ap.add_argument('--test', choices=('desktop', 'saveext', 'town', 'field', 'dungeon', 'portal', 'drain', 'bbs', 'relogin', 'story', 'floors'), default='desktop')
    ap.add_argument('--timeout', type=int, default=180)
    ap.add_argument('--test-card', action='store_true', help='load from the test save directory')
    ap.add_argument('--require-drain', action='store_true', help='require a completed Data Drain during the story run')
    ap.add_argument('--load', metavar='VOL:SLOT', help='boot from a save instead of a new game; VOL 1-3 retail directories, 4 IMOQ; SLOT 1-12')
    ap.add_argument('--cycles', type=int, default=6, help='logouts for --test relogin')
    ap.add_argument('--words', help='three comma-separated Chaos Gate word IDs')
    ap.add_argument('--keep', action='store_true', help='leave the emulator running')
    ap.add_argument('--play-streams', action='store_true', help='let cutscene streams play instead of skipping them')
    ap.add_argument('--voice', choices=('en', 'ja'), help='voice language for the boot (default: the save\'s)')
    ap.add_argument('--port', type=int, choices=(1, 2), default=1, help='memory card slot for --load and test saves')
    ap.add_argument('--from', dest='first', type=int, default=1, help='--test story: first main event group (Vol. 1: 1-30, Vol. 2: 100-115, Vol. 3: 200-218, Vol. 4: 300-317)')
    ap.add_argument('--to', dest='last', type=int, default=317, help='--test story: last main event group')
    ap.add_argument('--resume', action='store_true', help='--test story: load the latest kept save from before --from (see IMOQ_STORY_SAVES) and run on from it')
    ap.add_argument('--from-save', type=int, metavar='G', help='--test story: load the kept save of group G (a sidequest\'s too) '
                    'and run the main chain on from the main group it holds; with --with-side, its sidequests stay in later saves')
    ap.add_argument('--town', type=int, help='--test story, with --from-save: first make logging in land in this town (server), '
                    'for a sidequest save kept before sidequests returned to the main story\'s town')
    ap.add_argument('--log', action='store_true',
                    help='have PCSX2 write build/pcsx2_test.log and check it for alarms. Off by default: with story '
                         'characters on screen the game writes GS register 0x6E (as retail does; the GS ignores it) and '
                         'PCSX2 logs every write, which slows emulation to a third of full speed')
    ap.add_argument('--side', help='--test story: comma-separated sidequest (sub event) groups to run, starting from the kept save of '
                    'the main group they first open after (tools/story_side.py)')
    ap.add_argument('--stop-after-gate', action='store_true', help='--test story (debugging): stop once a Chaos Gate transfer lands '
                    'and leave the emulator there; with --side, the last listed sidequest is replayed')
    ap.add_argument('--gate-wait', type=float, default=0,
                    help='seconds to wait in town before a gate: for an online party to form')
    ap.add_argument('--with-side', action='store_true', help='--test story: play each sidequest inside the chain, right after the main '
                    'group it opens after')
    ap.add_argument('--jump', action='store_true', help='--test story: mark the groups before --from complete first (a new game, no save needed)')
    ap.add_argument('--save-data', help=argparse.SUPPRESS)
    ap.add_argument('--shot', metavar='PNG', help='save a screenshot of the screen when the test ends')
    ap.add_argument('--pine', action='store_true', help=argparse.SUPPRESS)
    ap.add_argument('--pine-probe', action='store_true', help=argparse.SUPPRESS)
    ap.add_argument('--pine-port', type=int, default=PINE_PORT, help=argparse.SUPPRESS)
    ap.add_argument('--pointer-size', type=int, choices=(4, 8), default=4, help=argparse.SUPPRESS)
    ap.add_argument('--hook', help=argparse.SUPPRESS)
    ap.add_argument('--pad', help=argparse.SUPPRESS)
    ap.add_argument('--entry', help=argparse.SUPPRESS)
    ap.add_argument('--entry-word', help=argparse.SUPPRESS)
    args = ap.parse_args()
    globals()['PINE_PORT'] = args.pine_port
    if args.test == 'relogin' and not 4 <= args.cycles <= 65535:
        ap.error('--cycles must be between 4 and 65535 for the allocation census')
    if args.words is None:
        args.words = '2,17,30' if args.test in ('portal', 'drain') else '0,13,26'
    words = [word.strip() for word in args.words.split(',')]
    if len(words) != 3 or any(not word.isdecimal() or int(word) > 1023 for word in words):
        ap.error('--words needs three word IDs in 0..1023')
    if args.pine_probe:
        # Exit 0 when something answers PINE on this port
        try:
            pine(15)
            sys.exit(0)
        except OSError:
            sys.exit(1)
    sys.exit(pine_main(args) if args.pine else linux_main(args))


if __name__ == '__main__':
    main()
