"""Vol. 2 sidequest (sub event) scenarios for tools/pcsx2_test.py --test story --side (see
docs/sidequests_vol2.md and tools/story_side.py).

Same conventions as the main story runners (tools/story_vol1.py to story_vol4.py), whose Story
actions these use: one function per sub event group (150-168), each starts on the desktop of a save
where the main story has reached its SIDEQUESTS entry's group and leaves its group complete; the
runner then lets the scene settle, logs out and saves (vol2_gNNN.psu).

The Super-ROM's event thread runs every volume's sub bank in every volume (ccThEvent), so most of
these stay open after the Vol. 3 conversion; only SIGN-02 to SIGN-05 check volumeNum == 2. Two
groups (GOB-10, SERVER2) need G115 complete, which in Vol. 2 is followed at once by the ending and
the conversion, so they can only start from a Vol. 3 save.
"""
import story_vol1
from story_vol1 import DUN_LOIREAG, TARGET_PC
from story_vol2 import TARGET_NPC
from story_vol3 import CARMINA_GADELICA, MAC_ANU, back_in_town, to_town

# Character IDs (party members and event PCs, type 2)
MARLO, SANJURO, NUKE, MOONSTONE, RACHEL, GARDENIA = 3, 4, 5, 7, 12, 13

# Chaos Gate word IDs (src/source/world_man.cpp eventAreaInfo; docs/sidequests_vol2.md)
GOBLIN_FIELDS = {  # Λ Detestable Vengeful ...: field only, the golden goblin runs in the field
    150: (130, 189, 151),  # Sunny Demon (53)
    151: (130, 189, 152),  # Messenger (54)
    152: (130, 189, 153),  # Scent (55)
    153: (130, 189, 154),  # New Truth (56)
    154: (130, 189, 155),  # Gate (57)
}
DEAD_LANDS = (173, 24, 191)  # Λ Lightless Distant Dead Lands (58)
SILENT_FOOTSTEP = (161, 23, 200)  # Λ Stalking Silent Footstep (59)
PAGAN_REMAINS = (7, 22, 201)  # Λ Collapsed Pagan Remains (60)
OBLIVIOUS_CABBAGE = (5, 17, 202)  # Λ Quiet Oblivious Cabbage (62)
SAND_TRAP = (162, 134, 203)  # Λ Bitter Hot-blooded Sand Trap (63)
HOPELESS_FOOTSTEP = (175, 25, 200)  # Λ Bottomless Hopeless Footstep (64)
RAW_ORE = (175, 176, 204)  # Λ Bottomless Guffawing Raw Ore (65)
MIRROR_WORLD = (162, 190, 205)  # Θ Bitter Fantasy Mirror World (66/67, protected)
GHOST_TOWN_EXIT = (2, 3)  # area 66's dungeon: B3 room 3 (D0471_room type 34) leads to area 67
WAVEMASTER = (125, 17, 299)  # Θ Rejecting Oblivious Wavemaster (120)
HOLY_GROUND = (1, 14, 27)  # Δ Hidden Forbidden Holy Ground (15); the church is its block 1

GOBLIN_THREAD = 14  # BBS thread of the golden goblin races: post N is GOB-(6 + N)
GOBLIN_CHALLENGE_STEP = 7  # the goblin's challenge (step 8, its defeat, completes the group)

# Collapsed Pagan Remains' trading circle (G157): who to talk to, in order, and the step that
# answers each one's "Trade?" prompt (the first choice, "Yes", is the cursor's default)
RACHEL_TRADES = ((101, 15), (98, 19), (100, 23), (99, 27))  # Dick, ANNE, Catherine, Bate
LOVE_ARCHERY_STEP = 31  # "This must be it. I'll take it to B1." (point 3, nothing active left)


def take_idol(s, done, desc):
    """Use the item statue (Gott Statue) in this statue room, then play on until done()."""
    s.open_statue()
    s.play_scene(done, desc)


def town_arrival(s):
    """Log in, then over to Carmina Gadelica (every Λ area's events name it as the gate's town)."""
    s.log_in()
    s.player_ready()
    to_town(s, CARMINA_GADELICA)


def event_fight(s, group, point, step, desc):
    """Walk to dungeon event point `point`, beat what its scene brings (a scene enemy or magic
    portal; the step waits for nothing to be left), then ride the return to town."""
    s.goto_point(point)
    s.defeat(lambda: s.step_done(group, step) or s.done(group), desc, timeout=600, point=point)
    s.play_scene(lambda: s.done(group) and back_in_town(s), 'back to town', timeout=600)


def golden_goblin(s, group):
    """GOB-6 to GOB-10: the top page posts the race (BBS 14/N) and its field's words. Alone (the
    gate refuses while anyone is along), the field's golden goblin challenges Kite; beating it gives
    the race's reward. The field has no dungeon: the group completes at the next scene change."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((GOBLIN_THREAD, group - min(GOBLIN_FIELDS)))
    s.until('the race posted', lambda: s.step_done(group, 1))
    town_arrival(s)
    s.gate(GOBLIN_FIELDS[group])
    s.play_scene(lambda: s.step_done(group, GOBLIN_CHALLENGE_STEP) and s.hook['playerReady'] == 1, 'the challenge')
    s.defeat(lambda: s.done(group), 'the golden goblin', timeout=600)
    s.play_scene(lambda: False, 'the reward')


def s150(s):
    """GOB-6: Stehoney R in Detestable Vengeful Sunny Demon; reward item (6, 61)."""
    golden_goblin(s, 150)


def s151(s):
    """GOB-7: Jonue R in Detestable Vengeful Messenger; reward item (7, 61)."""
    golden_goblin(s, 151)


def s152(s):
    """GOB-8: Zyan R in Detestable Vengeful Scent; reward item (8, 61)."""
    golden_goblin(s, 152)


def s153(s):
    """GOB-9: Albert R in Detestable Vengeful New Truth; reward item (9, 61)."""
    golden_goblin(s, 153)


def s154(s):
    """GOB-10: Martina R in Detestable Vengeful Gate; reward key item (15, 51). Needs G115 complete,
    so it only starts from a Vol. 3 save (whether that volume's BBS shows thread 14 is unverified)."""
    golden_goblin(s, 154)


def s155(s):
    """NUKE-1. Top page: BBS 15/0 gives Lightless Distant Dead Lands. Alone, its dungeon: point 1
    (B1) Nuke Usagimaru's talk show and its audience, point 2 (B2) Moonstone (event status 3 + 1,
    one of the three sightings G162 needs), point 3 (B3) Nuke's battle show: a scene enemy; once it
    is beaten, Nuke's address and back to Carmina Gadelica."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((15, 0))
    s.until('the BBS step', lambda: s.step_done(155, 1))
    town_arrival(s)
    s.gate(DEAD_LANDS)
    s.enter_dungeon()
    for point in (1, 2):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()
    event_fight(s, 155, 3, 11, "Nuke's battle show")


def s156(s):
    """MARLOWE-1. Top page: BBS 18/0 gives Stalking Silent Footstep. Alone, its dungeon: point 1
    (B1) Marlo argues with Justice and Peace (talking to them only repeats lines), point 2 (B3)
    Marlo and a scene enemy; once it is beaten, Marlo's address and back to Carmina Gadelica."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((18, 0))
    s.until('the BBS step', lambda: s.step_done(156, 1))
    town_arrival(s)
    s.gate(SILENT_FOOTSTEP)
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: False, 'Marlo, Justice and Peace')
    s.leave_floor()
    event_fight(s, 156, 2, 12, 'Marlo')


def s157(s):
    """RACHEL-1. Top page: BBS 16/0 gives Collapsed Pagan Remains. Dungeon point 1 (B1): Rachel's
    trading circle is one item short. Point 2 (B2): Moonstone (a G162 sighting). Point 3 (B3, the
    statue room): the Love Archery is the statue's item. Back at point 1, trade it round (Dick,
    ANNE, Catherine, Bate, answering each "Trade?" with Yes), then talk to Rachel: her address and
    back to Carmina Gadelica."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((16, 0))
    s.until('the BBS step', lambda: s.step_done(157, 1))
    town_arrival(s)
    s.gate(PAGAN_REMAINS)
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(157, 8) and s.hook['playerReady'] == 1, "Rachel's trading circle")
    s.goto_point(2)
    s.play_scene(lambda: False, 'Moonstone')
    s.leave_floor()
    s.goto_point(3)
    s.leave_floor()  # the step waits for nothing active on the floor
    s.goto_point(3)
    take_idol(s, lambda: s.step_done(157, LOVE_ARCHERY_STEP), 'the Love Archery')
    s.floor = 0  # "I'll take it to B1": the step moves the party to B1 room 1 (ccEvRoom)
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(157, 9) and s.hook['playerReady'] == 1, 'Rachel sees the Love Archery')
    for code, step in RACHEL_TRADES:
        s.talk(code, TARGET_NPC)
        s.play_scene(lambda: s.step_done(157, step) and s.hook['playerReady'] == 1, f'trade with NPC {code}')
    s.talk(RACHEL, TARGET_PC)
    s.play_scene(lambda: s.done(157) and back_in_town(s), 'Rachel', timeout=600)


def s159(s):
    """GALDE-3. Desktop: mail 119 gives Quiet Oblivious Cabbage. With Gardenia (the gate refuses
    without her), its dungeon: point 2 (B2) a talk about flowers, point 3 (B2) Moonstone (a G162
    sighting), point 4 (B3) a strong magic portal; once nothing is left, item (14, 7) and back to
    Carmina Gadelica. Point 1 (a line of hers) has no room in the dungeon's table."""
    s.to_desktop()
    s.read_mail(119)
    s.until('mail 119 read', lambda: s.step_done(159, 1))
    town_arrival(s)
    s.invite(GARDENIA)
    s.gate(OBLIVIOUS_CABBAGE)
    s.enter_dungeon()
    for point in (2, 3):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()
    event_fight(s, 159, 4, 11, 'the strong portal')


def s160(s):
    """SANJYURO-3. Desktop: mail 120 gives Bitter Hot-blooded Sand Trap. With Sanjuro (the gate
    refuses without him), its dungeon: point 1 is the B3 statue room, whose statue holds the
    Demonic Sword (key item 282). Once nothing is active there, Sanjuro takes the sword and gives
    item (0, 61); back to Carmina Gadelica."""
    s.to_desktop()
    s.read_mail(120)
    s.until('mail 120 read', lambda: s.step_done(160, 1))
    town_arrival(s)
    s.invite(SANJURO)
    s.gate(SAND_TRAP)
    s.enter_dungeon()
    s.goto_point(1)
    s.leave_floor()
    s.goto_point(1)
    # The script's take item does not check that Kite holds the sword; if the scene still waits,
    # the statue's item is what holds it
    if not s.play_scene(lambda: s.done(160) and back_in_town(s), 'Sanjuro and the sword', timeout=600):
        take_idol(s, lambda: s.done(160) and back_in_town(s), 'the Demonic Sword')


def s161(s):
    """NATUME-3. Desktop: mail 121 (Natsume's address is withdrawn) posts BBS 17/0-2; reading 17/0
    gives Bottomless Hopeless Footstep. Its dungeon: point 1 (B3) Natsume fights a scene enemy;
    once it is beaten, her talk and back to Carmina Gadelica."""
    s.to_desktop()
    s.read_mail(121)
    s.until('mail 121 read', lambda: s.step_done(161, 1))
    s.top_page()
    s.read_bbs((17, 0))
    s.until('the BBS step', lambda: s.step_done(161, 2))
    town_arrival(s)
    s.gate(HOPELESS_FOOTSTEP)
    s.enter_dungeon()
    s.leave_floor()
    event_fight(s, 161, 1, 5, "Natsume's fight")


def s162(s):
    """GETUCHOUSEKI (Moonstone). Opens once Moonstone has been seen three times (event status 3 = 3:
    G155 point 2, G157 point 2, G159 point 3). Desktop: mail 122 gives his address and Bottomless
    Guffawing Raw Ore. With Moonstone (the gate refuses without him), its dungeon: open every magic
    circle on every floor (empty ones included); once the last is done the event runs by itself
    (or at point 1); back to Carmina Gadelica."""
    s.to_desktop()
    s.read_mail(122)
    s.until('mail 122 read', lambda: s.step_done(162, 1))
    town_arrival(s)
    s.invite(MOONSTONE)
    s.gate(RAW_ORE)
    s.play_scene(lambda: s.step_done(162, 5) and s.hook['playerReady'] == 1, 'Moonstone in the field')
    # The step needs no enemy and no magic circle left at all, and the dungeon holds empty portals
    # on every floor marked like scene portals (entRoot 0), some in the point rooms, which floor
    # clearing passes over: open every portal on every floor, top to bottom, then stand at point 1
    s.enter_dungeon()
    while True:
        s.clear_enemies(desc=f'B{s.floor + 1} portals, empty ones too', timeout=story_vol1.PORTAL_CLEAR_SECONDS,
                        scene=True, event_rooms=True)
        s.player_ready()
        serial = s.hook['sceneSerial']
        if s.cmd('descend') != 1:
            break  # the bottom floor
        s.until('descend scene', lambda: s.hook['sceneSerial'] != serial and s.hook['playerReady'] == 1)
        s.floor += 1
    # Once the dungeon's last circle is done ("Dungeon Complete") the event runs by itself
    if not s.play_scene(lambda: s.done(162), 'Moonstone satisfied'):
        s.goto_point(1)
        s.play_scene(lambda: s.done(162), 'Moonstone satisfied', timeout=600)


def s163(s):
    """SERVER2. Needs G115 complete and mail 123 (from the Vol. 2 ending) read, so it only starts
    from a Vol. 3 save. The words open Bitter Fantasy Mirror World as area 66 (Θ, protected); its
    steps run in area 67, the ghost town, reached only through the area 66 dungeon's B3 room 3 (an
    event room: walking in changes the area, DUNGEON::GotoNextRoom's -255). There a magic portal
    brings the town's boss; once nothing is left in the field, item (9, 64) and back to Dun Loireag."""
    s.to_desktop()
    s.read_mail(123)
    s.until('mail 123 read', lambda: s.step_done(163, 1))
    s.log_in()
    s.player_ready()
    to_town(s, DUN_LOIREAG)
    s.gate(MIRROR_WORLD)
    s.enter_dungeon()
    while s.floor < GHOST_TOWN_EXIT[0]:
        s.leave_floor()
        s.take_stairs(False)
        s.floor += 1
    s.leave_floor()
    s.goto_room(GHOST_TOWN_EXIT[1])
    s.until('the ghost town', lambda: s.step_done(163, 2), 120)
    s.clear_enemies(lambda: s.done(163), 'the ghost town', timeout=story_vol1.PORTAL_CLEAR_SECONDS, scene=True)
    s.play_scene(lambda: s.done(163) and back_in_town(s), 'back to Dun Loireag', timeout=600)


def s164(s):
    """SIGN-01. Top page: BBS 58/0-2 (58/2 gives Rejecting Oblivious Wavemaster). Dun Loireag, its
    dungeon: point 2 is the arrival room (A-20, lines only), point 1 the B3 statue room: Mimiru;
    once nothing is active (the statue emptied too), item (2, 94) and back to Dun Loireag."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((58, 0), (58, 1), (58, 2))
    s.until('the BBS step', lambda: s.step_done(164, 1))
    s.log_in()
    s.player_ready()
    to_town(s, DUN_LOIREAG)
    s.gate(WAVEMASTER)
    s.enter_dungeon()
    s.play_scene(lambda: False, 'A-20')
    s.goto_point(1)
    # Point 1 is the statue room: "no active objects" counts its untaken item, then the floor
    s.finish_at_point(1, lambda: s.done(164), 'Mimiru')


def left_behind_memory(s, group):
    """SIGN-02 to SIGN-05 (Vol. 2 only): Mac Anu, Hidden Forbidden Holy Ground's church (the
    field's block 1) plays the next memory's cutscene (streams 127-130); two items and back to Mac
    Anu."""
    s.to_desktop()
    s.log_in()
    s.player_ready()
    to_town(s, MAC_ANU)
    s.gate(HOLY_GROUND)
    s.enter_dungeon()  # the church door: the field's other block
    s.play_scene(lambda: s.done(group) and back_in_town(s), 'the memory', timeout=600)


def s165(s):
    """SIGN-02: stream 127; key item 287 and item (12, 30)."""
    left_behind_memory(s, 165)


def s166(s):
    """SIGN-03: stream 128; key item 288 and item (12, 31)."""
    left_behind_memory(s, 166)


def s167(s):
    """SIGN-04: stream 129; key item 289 and item (12, 30)."""
    left_behind_memory(s, 167)


def s168(s):
    """SIGN-05: stream 130; key item 290 and item (12, 31)."""
    left_behind_memory(s, 168)


# Vol. 3's first group: the save GOB-10 and SERVER2 start from (they need G115 complete)
VOL3_START = 200

# group: (the main group whose kept save a run starts from, scenario). Chains run in order: GOB-6
# needs Vol. 1's GOB1-5 (G54), GALDE-3 G60, SANJYURO-3 G58, NATUME-3 G61; G162 needs G155, G157
# and G159's Moonstone sightings; SIGN-03 to SIGN-05 each need the one before.
SIDEQUESTS = {
    150: (103, s150),
    151: (103, s151),
    152: (108, s152),
    153: (108, s153),
    154: (VOL3_START, s154),
    155: (103, s155),
    156: (108, s156),
    157: (103, s157),
    159: (103, s159),
    160: (108, s160),
    161: (108, s161),
    162: (103, s162),
    163: (VOL3_START, s163),
    164: (110, s164),
    165: (101, s165),
    166: (106, s166),
    167: (110, s167),
    168: (114, s168),
}
