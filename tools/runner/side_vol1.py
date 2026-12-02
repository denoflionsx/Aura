"""Vol. 1 sidequest (sub event) scenarios for tools/pcsx2_test.py --test story --side G[,G...]
(see docs/sidequests_vol1.md and tools/story_side.py).

One function per Vol. 1 sub event group (50-62), using the Story actions of tools/story_vol1.py to
story_vol3.py. Each starts on the desktop of a save where the main story has reached its
`after_main_group` and plays until its group is complete; the side runner then logs out and saves.
Vol. 1's sub events stay live after the volume ends (the event thread walks groups 50-99 in every
volume), so G54 and G62, which need the Vol. 1 ending, start from the Vol. 2 start save (G100).
"""
from story_vol1 import DUN_LOIREAG, MAC_ANU, StoryError
from story_vol2 import dungeon_points
from story_vol3 import back_in_town, to_town

# Party members met in the sub events (character IDs)
SANJURO, NATSUME, GARDENIA = 4, 11, 13

# Chaos Gate word IDs (src/source/world_man.cpp eventAreaInfo; docs/sidequests_vol1.md)
SOMEONES_GIANT = (119, 137, 149)  # 16, protected (Virus Core T)
TOUCHSTONE = (116, 132, 150)  # 29
FAR_THUNDER = (119, 135, 158)  # 32
TRI_PANSY = (120, 136, 159)  # 33, Θ, built as a dungeon: its events are in dungeon 1
TREASURE_GEM = (121, 137, 160)  # 34, Θ
MELODY = (122, 296, 146)  # 35

# The Gob Kings' tag (GOB1-1 to GOB1-5): BBS thread 9, post (group - FIRST_GOBLIN), one Δ field each
GOBLIN_THREAD = 9
FIRST_GOBLIN = 50
GOBLIN_FIELDS = {
    50: (130, 145, 151),  # 28 Detestable Golden Sunny Demon
    51: (130, 145, 152),  # 39 Detestable Golden Messenger
    52: (130, 145, 153),  # 40 Detestable Golden Scent
    53: (130, 145, 154),  # 41 Detestable Golden New Truth
    54: (130, 145, 155),  # 42 Detestable Golden Gate
}
GOBLIN_UNLOCK_STEP = 1  # the BBS post read: the field's words
GOBLIN_CHALLENGE_STEP = 7  # the goblin's challenge on arrival
GOBLIN_TIMEOUT = 600  # the goblin runs from Kite across the whole field


def require(s, *groups):
    """A chained sub event's header needs the earlier ones complete: fail at once instead of
    waiting for steps that cannot run."""
    missing = [g for g in groups if not s.done(g)]
    if missing:
        raise StoryError(f'needs sub events {missing} complete first (run them earlier in the same --side list)')


def arrive(s, town):
    """Log in, let any main-story arrival scene play, then go to town's server (an area's events
    check the area as entered from its own server's Chaos Gate)."""
    s.log_in()
    s.play_scene(lambda: False, 'arrival')
    to_town(s, town)
    s.play_scene(lambda: False, f'town {town}')


def bbs_unlock(s, group, thread, post, step=1):
    """Top page: the sub event's first step posts its BBS thread on arrival; reading the post gives
    the area's words (step `step`). Back to the desktop afterwards."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((thread, post))
    s.until(f'S{group}: the BBS step', lambda: s.step_done(group, step))
    s.log_out()


def open_gott_statue(s):
    """Open the room's Gott Statue and take its three items (the event dungeon's room itemID is the
    third: the Kotetsu Sword in Far Thunder, the Spiral Edge in Melody)."""
    s.open_statue()


def goblin(s, group):
    """The Gob Kings' tag: BBS 9/(group - 50) gives a Δ field; from Mac Anu, alone (any party member
    makes the event block the words), gate there; a golden goblin appears beside Kite and runs.
    Catching and defeating it gives the reward."""
    bbs_unlock(s, group, GOBLIN_THREAD, group - FIRST_GOBLIN, GOBLIN_UNLOCK_STEP)
    arrive(s, MAC_ANU)  # a party disbands on logging out: Kite is alone, as the event needs
    s.gate(GOBLIN_FIELDS[group])
    s.play_scene(lambda: s.step_done(group, GOBLIN_CHALLENGE_STEP) and s.hook['playerReady'] == 1,
                 "the goblin's challenge")
    s.defeat(lambda: s.done(group), 'the golden goblin', timeout=GOBLIN_TIMEOUT)


def s50(s):
    """GOB1-1 (after G11): Stehoney in Detestable Golden Sunny Demon; item (6, 60)."""
    goblin(s, 50)


def s51(s):
    """GOB1-2 (after G17 and S50): Jonue in Detestable Golden Messenger; item (7, 60)."""
    require(s, 50)
    goblin(s, 51)


def s52(s):
    """GOB1-3 (after G21 and S51): Detestable Golden Scent; item (8, 60)."""
    require(s, 51)
    goblin(s, 52)


def s53(s):
    """GOB1-4 (after G24 and S52): Detestable Golden New Truth; item (9, 60)."""
    require(s, 52)
    goblin(s, 53)


def s54(s):
    """GOB1-5 (after the Vol. 1 ending, G31, and S53): Detestable Golden Gate; key item 50. Runs
    from the Vol. 2 start save."""
    require(s, 53)
    goblin(s, 54)


def s55(s):
    """LV UP (after G12): BBS 10/1 gives Discovered Primitive Touchstone; arriving in its field from
    Mac Anu completes the group."""
    bbs_unlock(s, 55, 10, 1)
    arrive(s, MAC_ANU)
    s.gate(TOUCHSTONE)
    s.until('Touchstone reached', lambda: s.done(55))


def s58(s):
    """SANJURO (after G21): BBS 11/4 gives Hideous Destroyer's Far Thunder. Dungeon point 1 (B1
    room 0): Sanjuro. Point 2 (B3 room 5, the Gott Statue room): the statue holds the Kotetsu Sword;
    taking it sends Kite back to point 1, where "Give" (the first choice) gives Sanjuro the sword for
    his address and item (12, 1), and the game returns to Mac Anu."""
    bbs_unlock(s, 58, 11, 4)
    arrive(s, MAC_ANU)
    s.gate(FAR_THUNDER)
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: False, 'Sanjuro')
    s.goto_point(2)
    # The statue's sword is what point 2's step 5 waits for ("no active objects" counts the untaken
    # item): once Kite has it, "(Sanjuro was looking for this.)" and a room change to point 1 (B1),
    # where his "Give" (step 6; OK picks "Give", choice 1) sends the game back to Mac Anu
    open_gott_statue(s)
    s.play_scene(lambda: s.done(58), 'the Kotetsu Sword for Sanjuro', timeout=600)
    if not s.done(58):
        s.floor = 0 if s.step_done(58, 5) else s.floor  # the room change put the party on B1
        s.goto_point(1)
        s.play_scene(lambda: s.done(58), 'the Kotetsu Sword for Sanjuro', timeout=300)
    s.until('back in Mac Anu', lambda: back_in_town(s), 300)


def s59(s):
    """GALDE01 (after G21): BBS 12/10 gives Soft Solitary Tri Pansy (Θ). The area is built as a
    dungeon; its down stairs lead into dungeon 1, where the events are. Point 1: Heril forces the
    love letter (key item 58) on Kite. Points 2-4 (the stair rooms of B1-B3): Gardenia runs on.
    Point 5 (B4 room 2): a scene enemy; once it is beaten, Gardenia takes the letter, gives her
    address, and the game returns to Dun Loireag."""
    bbs_unlock(s, 59, 12, 10)
    arrive(s, DUN_LOIREAG)
    s.gate(TRI_PANSY)
    s.leave_floor()
    s.take_stairs(up=False)
    s.floor = 0
    s.play_scene(lambda: s.step_done(59, 3) and s.hook['playerReady'] == 1, 'the love letter')
    for point in (2, 3, 4):
        s.goto_point(point)
        s.play_scene(lambda: False, f'Gardenia at point {point}')
    s.goto_point(5)
    s.defeat(lambda: s.step_done(59, 16) or s.done(59), 'the scene enemy', point=5)
    s.play_scene(lambda: s.done(59), 'Gardenia takes the letter', timeout=600)
    s.until('back in Dun Loireag', lambda: back_in_town(s), 300)


def s60(s):
    """GALDE02 (after G24 and S59): the desktop delivers mail 83; reading it gives Beautiful
    Someone's Treasure Gem (Θ). Party: Gardenia. Field scene, dungeon point 1 (B1 room 0), then
    point 2 (B3 room 5) once no enemy is left: back to Dun Loireag."""
    require(s, 59)
    s.to_desktop()
    s.read_mail(83)
    s.until('mail 83 read', lambda: s.step_done(60, 1))
    arrive(s, DUN_LOIREAG)
    s.invite(GARDENIA)
    s.gate(TREASURE_GEM)
    s.play_scene(lambda: s.step_done(60, 6) and s.hook['playerReady'] == 1, 'Gardenia in the field')
    dungeon_points(s, (1, 2), 60, 'back to Dun Loireag')


def s61(s):
    """NATSUME (after G17): BBS 11/1 gives Raging Passionate Melody. Dungeon point 1 (B1 room 0):
    Natsume (her lines when Kite comes near marker 0). Point 2 (B3 room 5): the Gott Statue holds the
    Spiral Edge. With it, "Give" (the first choice; it can run at once in the statue room) gives
    her the sword for her address, and the game returns to Mac Anu."""
    bbs_unlock(s, 61, 11, 1)
    arrive(s, MAC_ANU)
    s.gate(MELODY)
    s.enter_dungeon()
    s.goto_point(1)
    s.goto_marker(0)  # optional lines (step 3)
    s.play_scene(lambda: False, 'Natsume')
    s.goto_point(2)
    s.play_scene(lambda: False, 'the statue room')
    open_gott_statue(s)
    # With the Spiral Edge, Natsume's "Give" (step 5) can run at once, in the statue room; OK picks
    # "Give" (choice 1) and the game returns to Mac Anu. Otherwise it runs back at point 1.
    s.play_scene(lambda: s.done(61), 'the Spiral Edge for Natsume', timeout=300)
    if not s.done(61):
        s.goto_point(1)
        s.play_scene(lambda: s.done(61), 'the Spiral Edge for Natsume', timeout=300)
    s.until('back in Mac Anu', lambda: back_in_town(s), 300)


def s62(s):
    """SERVER1 (after the Vol. 1 ending, G31, which delivers mail 84; runs from the Vol. 2 start
    save): reading mail 84 gives Virus Core T and Hideous Someone's Giant (protected). From Mac Anu,
    hack its gate; dungeon point 1 (B2 room 3): a magic portal (code 214); once nothing is left,
    back to Mac Anu."""
    s.to_desktop()
    s.read_mail(84)
    s.until('mail 84 read', lambda: s.step_done(62, 1))
    arrive(s, MAC_ANU)
    s.gate(SOMEONES_GIANT)  # opens the gate hack menu, filled with Virus Core T
    s.enter_dungeon()
    s.goto_point(1)
    s.defeat(lambda: s.step_done(62, 4) or s.done(62), "the airship's monster", point=1)
    s.until('back in Mac Anu', lambda: s.done(62) and back_in_town(s), 300)


# group: (the main group whose kept save is the earliest valid start, scenario). Chains (GOB1-1..5,
# GALDE01 -> 02) need the earlier group in the same --side run; G100 is the Vol. 2 start, the first
# save after the Vol. 1 ending (G31).
SIDEQUESTS = {
    50: (11, s50),
    51: (17, s51),
    52: (21, s52),
    53: (24, s53),
    54: (100, s54),
    55: (12, s55),
    58: (21, s58),
    59: (21, s59),
    60: (24, s60),
    61: (17, s61),
    62: (100, s62),
}
