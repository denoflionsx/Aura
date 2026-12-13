"""Vol. 3 sidequest scenarios (sub events 250-275) for tools/pcsx2_test.py --test story --side (see
docs/sidequests_vol3.md and tools/story_side.py).

Same conventions as tools/story_vol1.py to story_vol4.py, whose actions these use: one function per
sub event group, every scenario starts and ends on the desktop and leaves its group complete.
SIDEQUESTS maps each group to the main group after which it can run and its scenario; groups that
share a main group run in group order, which keeps the chains (G250 -> G251 ..., G262 -> G266, the
SEARCH groups G267 -> G275) in order.

The sub event banks run in every volume on the Super-ROM, so G254 and G263, which need G218 (whose
ending converts the game to Vol. 4), run after G301. Most groups also need the same character's
Vol. 2 sidequest complete; see the doc.
"""
from story_vol1 import DUN_LOIREAG, MAC_ANU, ROOM_STEP, StoryError
from story_vol2 import TARGET_NPC, dungeon_points
from story_vol3 import CARMINA_GADELICA, FORT_OUPH, to_town

# Party members' character IDs (evdecode's names)
MARLO, SANJURO, NUKE, MOONSTONE, RACHEL, GARDENIA, RYOKO = 3, 4, 5, 7, 12, 13, 14

GAMBLER_THREAD = 24  # BBS thread whose posts 0-4 open the Gambler fields (G250-G254)
GAMBLER_STEP_TALK, GAMBLER_STEP_DONE = 7, 8  # Stehoney T's lines; nothing left: the reward
# Each Gambler group's BBS post and Chaos Gate words (Detestable Gambler's ...)
GAMBLER_FIELDS = {
    250: (0, (130, 233, 151)),  # Sunny Demon
    251: (1, (130, 233, 152)),  # Messenger
    252: (2, (130, 233, 153)),  # Scent
    253: (3, (130, 233, 154)),  # New Truth
    254: (4, (130, 233, 155)),  # Gate
}
STEP_MAIL_READ = 1  # partner groups: the mail read, which opens the area

# Sanjuro's quiz dungeon (G260): each question's event point, the room its answering exit leads
# into, and the answer. The exits are warp doors (D0641_room's flags are 1-based warpPoint indices):
# the right one warps ahead or is a plain door, the wrong ones warp back to B1 room 1. Every quiz
# room sets both side flags, where retail and DUNGEON::GotoNextRoom agree: next2 ("East") takes the
# flag at 0x34, next3 ("West") the one at 0x30
QUIZ_ANSWERS = (
    (2, 4, 'east'),  # B1 room 2: "A penny earned is a penny saved" (next2, warp 1 to room 7)
    (3, 10, 'north'),  # B1 room 7: "Patience is a virtue" (a plain door)
    (4, 4, 'west'),  # B2 room 2: "A friend in need is a friend indeed" (next3, warp 2 to room 5)
    (5, 6, 'west'),  # B2 room 5: "Two heads are better than one" (next3, warp 3 to room 8)
    (6, 11, 'north'),  # B2 room 8: "One man's junk is another man's treasure" (a plain door)
)

# SEARCH groups: the character's NPC code and the towns of its six stops, in order. The talk steps
# are 2, 4, ..., 12, except Tsukasa's (1, 3, ..., 11)
SEARCHES = {
    267: ('Mimiru', 160, (MAC_ANU, DUN_LOIREAG, MAC_ANU, CARMINA_GADELICA, FORT_OUPH, DUN_LOIREAG)),
    268: ('BT', 165, (CARMINA_GADELICA, FORT_OUPH, DUN_LOIREAG, MAC_ANU, FORT_OUPH, CARMINA_GADELICA)),
    269: ('Bear', 161, (DUN_LOIREAG, MAC_ANU, CARMINA_GADELICA, FORT_OUPH, DUN_LOIREAG, CARMINA_GADELICA)),
    270: ('Sora', 166, (FORT_OUPH, MAC_ANU, CARMINA_GADELICA, FORT_OUPH, DUN_LOIREAG, FORT_OUPH)),
    271: ('Crim', 163, (CARMINA_GADELICA, FORT_OUPH, DUN_LOIREAG, MAC_ANU, CARMINA_GADELICA, FORT_OUPH)),
    272: ('Silver Knight', 164, (MAC_ANU, CARMINA_GADELICA, DUN_LOIREAG, FORT_OUPH, DUN_LOIREAG, MAC_ANU)),
    273: ('A-20', 167, (DUN_LOIREAG, MAC_ANU, FORT_OUPH, CARMINA_GADELICA, MAC_ANU, FORT_OUPH)),
    274: ('Subaru', 162, (FORT_OUPH, MAC_ANU, DUN_LOIREAG, FORT_OUPH, CARMINA_GADELICA, MAC_ANU)),
    275: ('Tsukasa', 159, (MAC_ANU, DUN_LOIREAG, CARMINA_GADELICA, FORT_OUPH, FORT_OUPH, DUN_LOIREAG)),
}
TSUKASA = 275


# -- helpers --------------------------------------------------------------------------------------
def take_exit(s, room, door):
    """Leave this room through the exit into adjacent `room` (one door step: the player's own door
    collision, so a warp door warps)."""
    s.player_ready()
    serial = s.hook['sceneSerial']
    result = s.cmd('goto_room', room)
    if result != ROOM_STEP:
        raise StoryError(f'the {door} exit (room {room}) refused ({result})')
    s.until(f'the {door} exit', lambda: s.hook['sceneSerial'] != serial and s.hook['playerReady'] == 1)


def start_with_partner(s, group, mail, member, words):
    """Desktop: the group's mail opens its Σ area. Fort Ouph: invite the partner the gate asks for
    and enter the words."""
    s.to_desktop()
    s.read_mail(mail)
    s.until(f'mail {mail} read', lambda: s.step_done(group, STEP_MAIL_READ))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.player_ready()
    s.invite(member)
    s.gate(words)


def gambler(s, group):
    """Top page: Stehoney T's BBS post opens a Gambler field. Alone (anyone along blocks the
    words), Fort Ouph: the field. Its golden goblins appear on arrival; once none is left, the
    reward completes the group in the field."""
    post, words = GAMBLER_FIELDS[group]
    s.to_desktop()
    s.top_page()  # arriving posts the thread's next message
    s.read_bbs((GAMBLER_THREAD, post))
    s.until('the BBS step', lambda: s.step_done(group, 1))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate(words)
    s.play_scene(lambda: s.step_done(group, GAMBLER_STEP_TALK), 'Stehoney T')
    s.defeat(lambda: s.step_done(group, GAMBLER_STEP_DONE) or s.done(group), 'the golden goblins')
    s.end_at_desktop()


def search(s, group):
    """A SEARCH character appears in one town after another, on each arrival: talk to them in each
    town in turn. A stop in the same town as the last one needs a new arrival, so log out and in."""
    name, npc, towns = SEARCHES[group]
    first_talk = 1 if group == TSUKASA else 2
    s.to_desktop()
    s.log_in()
    here = None
    for stop, town in enumerate(towns):
        step = first_talk + 2 * stop
        if s.step_done(group, step):
            continue
        if town == here:
            s.to_desktop()
            s.log_in()  # back at the last town: a new arrival
        else:
            to_town(s, town)  # already there after logging in: that arrival counted
        here = town
        s.talk(npc, TARGET_NPC)
        s.play_scene(lambda: s.step_done(group, step), f'{name} in town {town}')
    s.until(f'{name} found everywhere', lambda: s.done(group))
    s.end_at_desktop()


# -- scenarios: one per sub event group -----------------------------------------------------------
def s250(s):
    """Stehoney T, round 1: BBS 24/0, Detestable Gambler's Sunny Demon. Reward (6, 62)."""
    gambler(s, 250)


def s251(s):
    """Round 2: BBS 24/1, Detestable Gambler's Messenger. Reward (7, 62)."""
    gambler(s, 251)


def s252(s):
    """Round 3 (after G210): BBS 24/2, Detestable Gambler's Scent. Reward (8, 62)."""
    gambler(s, 252)


def s253(s):
    """Round 4 (after G210): BBS 24/3, Detestable Gambler's New Truth. Reward (9, 62)."""
    gambler(s, 253)


def s254(s):
    """Round 5 (after G218, so in Vol. 4): BBS 24/4, Detestable Gambler's Gate. Key item 52."""
    gambler(s, 254)


def s255(s):
    """Desktop: mail 176 opens Attracting Fated Ebb and Flow. With Nuke, dungeon point 1: an enemy;
    once it is gone, his talk and back to Fort Ouph."""
    start_with_partner(s, 255, 176, NUKE, (206, 221, 244))
    s.enter_dungeon()
    s.leave_floor()  # point 1's scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.done(255), 'the enemy', point=1)
    s.play_scene(lambda: s.done(255), 'back to Fort Ouph', timeout=600)
    s.end_at_desktop()


def s256(s):
    """Desktop: mail 177. Top page: BBS 1/4 opens Spun Bloody Tragedy. With Marlo, dungeon point 1:
    the Necrotic Eye; once it is gone the room reloads, his old party turns up, back to Fort
    Ouph."""
    s.to_desktop()
    s.read_mail(177)
    s.until('mail 177 read', lambda: s.step_done(256, 1))
    s.top_page()
    s.read_bbs((1, 4))
    s.until('the BBS step', lambda: s.step_done(256, 2))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.player_ready()
    s.invite(MARLO)
    s.gate((207, 234, 245))
    s.enter_dungeon()
    s.leave_floor()  # point 1's scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(256, 9) or s.done(256), 'the Necrotic Eye', point=1)
    s.play_scene(lambda: s.done(256), 'Tsutomu and Touru, then Fort Ouph', timeout=600)
    s.end_at_desktop()


def s257(s):
    """Desktop: mail 178 opens Expansive Corrupted Ridgeline. With Rachel: Kida at point 1 (Red
    Sword), Akai at point 3 (Blue Boots), Aoyama at point 4 (Yellow Cap), whose scene moves the party
    back to Kida (B1 room 1), who pays; back to Fort Ouph. Each hand-over runs when Kite stands near
    the NPC's marker."""
    start_with_partner(s, 257, 178, RACHEL, (2, 16, 246))
    s.enter_dungeon()
    for point, marker, step, who in ((1, 0, 6, 'Kida'), (3, 1, 12, 'Akai'), (4, 8, 15, 'Aoyama')):
        s.goto_point(point)
        s.goto_marker(marker)
        s.play_scene(lambda: s.step_done(257, step), who)
    s.floor = 0  # Aoyama's step ends with an event room change to Kida's room
    s.play_scene(lambda: s.done(257), 'Kida, then Fort Ouph', timeout=600)
    s.end_at_desktop()


def s259(s):
    """Desktop: mail 179 opens Dolorous Promised Clavicle. With Gardenia, dungeon points 1 and 2
    (lines), then point 3, the statue room: once the Gott statue is open, her goodbye and back to
    Fort Ouph."""
    start_with_partner(s, 259, 179, GARDENIA, (40, 56, 247))
    s.enter_dungeon()  # point 1 is the arrival room
    s.play_scene(lambda: s.step_done(259, 5), 'point 1')
    s.goto_point(2)
    s.play_scene(lambda: s.step_done(259, 6), 'point 2')
    s.leave_floor()
    s.goto_point(3)
    s.open_statue()  # the Gott statue (item U012): "no active objects" waits for it
    s.play_scene(lambda: s.done(259), 'back to Fort Ouph', timeout=600)
    s.end_at_desktop()


def s260(s):
    """Desktop: mail 180 opens Soaring Sky Madness Compass. With Sanjuro: the quiz master at point
    1, then five questions, each answered by the exit taken (a wrong one warps back to the start).
    Point 7: the Gott statue holds the Tonosama Sword, which Sanjuro takes; back to Fort Ouph."""
    start_with_partner(s, 260, 180, SANJURO, (39, 54, 248))
    s.enter_dungeon()  # point 1, the quiz master, is the arrival room
    s.play_scene(lambda: False, 'the quiz master')
    s.goto_point(2)  # plain doors from the arrival room
    for point, room, door in QUIZ_ANSWERS:
        if point == 4:
            # Point 3's north exit leads to B1's stairs; B2's first question is past its arrival room
            s.goto_point(point)
        s.play_scene(lambda: False, f'the question at point {point}')
        take_exit(s, room, door)
    s.goto_point(7)  # point 6's north exit leads to B2's stairs
    s.open_statue()  # the Gott statue (Tonosama Sword, E283): "no active objects" waits for it
    s.play_scene(lambda: s.done(260), 'Sanjuro, then Fort Ouph', timeout=600)
    s.end_at_desktop()


def s261(s):
    """Desktop: mail 181 opens Dying Grieving Battlefield. With Moonstone, point 1 (lines), then
    point 2, the statue room: the Gott statue holds the Moon Knife, which Moonstone takes; back to
    Fort Ouph."""
    start_with_partner(s, 261, 181, MOONSTONE, (44, 53, 249))
    s.enter_dungeon()  # point 1 is the arrival room
    s.play_scene(lambda: s.step_done(261, 5), 'point 1')
    s.leave_floor()
    s.goto_point(2)
    s.open_statue()  # the Gott statue (Moon Knife, E284): "no active objects" waits for it
    s.play_scene(lambda: s.done(261), 'Moonstone, then Fort Ouph', timeout=600)
    s.end_at_desktop()


def s262(s):
    """Top page: BBS 26/0 opens Cracked Worst Milestone. Dungeon point 3 (B5): walking up to
    Terajima Ryoko sends both back to Fort Ouph, where she gives her address. Points 1 and 2 only
    hold lines."""
    s.to_desktop()
    s.top_page()  # arriving posts 26/0
    s.read_bbs((26, 0))
    s.until('the BBS step', lambda: s.step_done(262, 1))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate((220, 58, 66))
    s.enter_dungeon()
    for point, step in ((1, 3), (2, 6)):
        s.goto_point(point)
        s.goto_marker(point - 1)
        s.play_scene(lambda: s.step_done(262, step), f'point {point}')
    s.leave_floor()  # point 3's scene ends the dungeon
    s.goto_point(3)
    s.goto_marker(2)
    s.play_scene(lambda: s.done(262), 'Terajima Ryoko, then Fort Ouph', timeout=600)
    s.end_at_desktop()


def s263(s):
    """Vol. 4: desktop: mail 182 (from G219) opens Pulsating Sea of Cloud Whale. From Carmina
    Gadelica, dungeon point 1 (B4): the infection's root; once it is gone, back to Carmina
    Gadelica."""
    s.to_desktop()
    s.read_mail(182)
    s.until('mail 182 read', lambda: s.step_done(263, 1))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.gate((48, 222, 250))
    s.enter_dungeon()
    s.leave_floor()  # point 1's scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.done(263), 'the root of the infection', timeout=600, point=1)
    s.play_scene(lambda: s.done(263), 'back to Carmina Gadelica', timeout=600)
    s.end_at_desktop()


def s264(s):
    """Top page: BBS 59/0 opens Stalking Betrayed Nothingness. From Carmina Gadelica, dungeon point
    1: cutscene 126, item (0, 80), back to Carmina Gadelica."""
    s.to_desktop()
    s.top_page()  # arriving posts 59/0-2
    s.read_bbs((59, 0))
    s.until('the BBS step', lambda: s.step_done(264, 1))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.gate((161, 300, 38))
    dungeon_points(s, (1,), 264, 'back to Carmina Gadelica')
    s.end_at_desktop()


def s265(s):
    """Vol. 3 only. From Fort Ouph, Abrasive False Tragedy (no event opens it; the words are
    known). A-20 waits in the arrival room (Crystal Stone, Grunty Food). Point 2 (B4): Elk and a
    scene enemy, cutscene 131; once it is gone the room reloads, cutscene 132, item (1, 73)."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate((172, 81, 245))
    s.enter_dungeon()
    s.goto_marker(0)  # optional: A-20's gifts
    s.play_scene(lambda: s.step_done(265, 2), 'A-20')
    s.leave_floor()  # point 2's scene reloads the room
    s.goto_point(2)
    s.defeat(lambda: s.step_done(265, 6) or s.done(265), 'the scene enemy', point=2)
    s.play_scene(lambda: s.done(265), 'cutscene 132', timeout=600)
    s.end_at_desktop()


def s266(s):
    """Desktop: mail 322 opens Generous Bemused Virgin. With Terajima Ryoko, dungeon point 1:
    cutscene 133 completes the group in the dungeon."""
    start_with_partner(s, 266, 322, RYOKO, (166, 180, 302))
    s.enter_dungeon()
    s.leave_floor()
    s.goto_point(1)
    s.play_scene(lambda: s.done(266), 'cutscene 133', timeout=600)
    s.end_at_desktop()


def s267(s):
    """SEARCH Mimiru (needs Vol. 2's key item 287, from G165)."""
    search(s, 267)


def s268(s):
    """SEARCH BT."""
    search(s, 268)


def s269(s):
    """SEARCH Bear (needs Vol. 2's key item 288, from G166)."""
    search(s, 269)


def s270(s):
    """SEARCH Sora."""
    search(s, 270)


def s271(s):
    """SEARCH Crim (needs Vol. 2's key item 290, from G168)."""
    search(s, 271)


def s272(s):
    """SEARCH Silver Knight."""
    search(s, 272)


def s273(s):
    """SEARCH A-20 (needs Vol. 2's key item 289, from G167)."""
    search(s, 273)


def s274(s):
    """SEARCH Subaru."""
    search(s, 274)


def s275(s):
    """SEARCH Tsukasa: appears once all eight other searches are done (event status 41 = 8)."""
    search(s, 275)


# Fort Ouph opens in G203; the Gambler, partner and Ryoko groups need G204 or G210; G254 and G263
# need G218, whose ending converts the game to Vol. 4 (G301 unlocks logging in again)
SIDEQUESTS = {
    250: (204, s250), 251: (204, s251), 252: (210, s252), 253: (210, s253), 254: (301, s254),
    255: (204, s255), 256: (204, s256), 257: (210, s257), 259: (204, s259), 260: (204, s260),
    261: (210, s261), 262: (204, s262), 263: (301, s263), 264: (201, s264), 265: (203, s265),
    266: (204, s266), 267: (203, s267), 268: (203, s268), 269: (203, s269), 270: (203, s270),
    271: (203, s271), 272: (203, s272), 273: (203, s273), 274: (203, s274), 275: (203, s275),
}
