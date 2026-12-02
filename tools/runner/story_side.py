"""Sidequest (sub event) runner for tools/pcsx2_test.py --test story: --side G[,G...] runs chosen
sidequests from a kept main-story save; --with-side plays each one inside the main chain, right after
the main group it opens after.

Each volume's sidequests live in tools/side_volN.py as SIDEQUESTS = {group: (after_main_group,
scenario)}: the scenario plays the sub event from a desktop where the main story has reached
`after_main_group`, and must leave the group complete. Like the main story, each starts and ends on
the desktop and is saved after (volN_gNNN.psu: sub event groups never clash with main ones).

The event thread checks every volume's sub events in every volume (evmng.cpp ccThEvent), so a
sidequest stays open past its own volume unless its script checks the volume, and later ones may
need earlier volumes' sidequests complete. Main-story saves hold no sidequest progress: a --side run
must include every sidequest the chosen ones depend on.
"""
import importlib
import re
import subprocess
import sys
import time
from pathlib import Path

from story_vol1 import StoryError


class SidequestSkipped(StoryError):
    """A sidequest whose header can never be met by the runner yet (a known gap): reported, not a
    failure, so a chain runs on."""

VOLUMES = (1, 2, 3, 4)


def sidequests():
    """Every volume's SIDEQUESTS merged; volumes without a side module yet are skipped."""
    table = {}
    for volume in VOLUMES:
        try:
            module = importlib.import_module(f'side_vol{volume}')
        except ModuleNotFoundError:
            continue
        table.update(module.SIDEQUESTS)
    return table


# Prerequisites the scripts check some other way than "event complete": G162 opens once the three
# Moonstone sightings (event status 3 = 3) are done, in G155, G157 and G159
EXTRA_PREREQUISITES = {162: (155, 157, 159)}
HEADER_GROUP = re.compile(r'event complete \[grp=(\d+)\]')


def prerequisites(group):
    """The sidequests `group` needs complete first: the sub events in its script's header ("runs
    when: event complete [grp=N]", via tools/evdecode.py), plus EXTRA_PREREQUISITES."""
    decoded = subprocess.run([sys.executable, str(Path(__file__).with_name('evdecode.py')), '--group', str(group)],
                             capture_output=True, text=True).stdout
    header = next((line for line in decoded.splitlines() if 'runs when:' in line), '')
    needs = [int(g) for g in HEADER_GROUP.findall(header) if int(g) % 100 >= 50]
    return needs + [g for g in EXTRA_PREREQUISITES.get(group, ()) if g not in needs]


def with_prerequisites(groups):
    """`groups` with every sidequest they need added before them, in a playable order."""
    ordered = []

    def add(group, chain=()):
        if group in ordered:
            return
        if group in chain:
            raise SystemExit(f'sidequest prerequisites loop at S{group}')
        for need in prerequisites(group):
            add(need, chain + (group,))
        ordered.append(group)
    for group in groups:
        add(group)
    return ordered


# Main groups whose kept save has the party's member addresses held back (event opcode 0x54 stores
# them, 0x55 gives them back): a volume's opening step stores them as soon as the last volume's group
# completes, so its save holds them back (only BlackRose's, in Vol. 2), and a sidequest that invites
# a member there is refused. Such a run starts from the save after the story gives them back
# (G101 step 27, G205 step 1, G302 step 0); no sidequest closes later, save S165-S168 (Vol. 2 only)
# and S265 (Vol. 3 only), which these later saves still are.
ADDRESSES_BACK_AFTER = {100: 101, 200: 205, 201: 205, 202: 205, 203: 205, 204: 205, 300: 302, 301: 302}


def start_group(groups):
    """The main group whose save a run of these sidequests starts from: the latest any of them needs
    (past a save that holds the member addresses back)."""
    table = sidequests()
    missing = [g for g in groups if g not in table]
    if missing:
        raise SystemExit(f'no sidequest scenario for groups {missing}')
    start = max(table[g][0] for g in groups)
    return ADDRESSES_BACK_AFTER.get(start, start)


def play(story, group, scenario):
    """One sidequest, from the desktop back to it, then saved. Returns non-zero on failure."""
    if story.done(group):
        print(f'  S{group}: already complete')
        return 0
    start = time.time()
    town = story.last_town()  # where the main story left off: logging in after the save lands there
    try:
        scenario(story)
        story.until(f'S{group} complete', lambda: story.done(group), 120)
        story.end_at_desktop()
        story.return_to_town(town)
        story.save(group)
    except SidequestSkipped as e:
        print(f'  S{group}: SKIPPED: {e}')
        story.end_at_desktop()
        return 0
    except StoryError as e:
        print(f'  S{group}: {e} (event word {story.word(group):#x})')
        return 1
    print(f'  S{group}: complete in {time.time() - start:.1f}s')
    return 0


def run(story, groups):
    table = sidequests()
    for group in groups:
        if play(story, group, table[group][1]):
            return 1
    return 0


def after_main(story, main_group):
    """For the main chain (--with-side): play every sidequest that opens after main_group, in group
    order."""
    for group, (after, scenario) in sorted(sidequests().items()):
        # (past a main group whose end holds the member addresses back, as start_group does)
        if ADDRESSES_BACK_AFTER.get(after, after) == main_group and play(story, group, scenario):
            return 1
    return 0
