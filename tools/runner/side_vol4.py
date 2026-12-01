"""Vol. 4 sidequest scenarios for tools/pcsx2_test.py --test story --side G[,G...] (see
docs/sidequests_vol4.md and tools/story_side.py).

One function per Vol. 4 sub event group (350-361), same conventions as tools/story_vol1.py to
story_vol4.py, whose actions these use: every scenario starts and ends on the desktop and leaves its
group complete (or finished, bit 63, which the next scene change turns complete); the runner saves
after each one (vol4_gNNN.psu).

SIDEQUESTS maps each group to the main group whose kept save a run starts from and its scenario.
Most Vol. 4 sub events also need a sub event of an earlier volume complete (REQUIRES); kept main
story saves have none, so those scenarios fail at their first step unless the save already holds
it. G361's prerequisite (G264) is short and is played inline.
"""
import gifts
from story_side import SidequestSkipped
from story_vol1 import BLACKROSE, ELK, StoryError
from story_vol3 import CARMINA_GADELICA, FORT_OUPH, to_town
from story_vol4 import LIA_FAIL

# Character IDs (docs/walkthrough_vol1.md lists the main cast)
MARLO, MOONSTONE, RACHEL, TERAJIMA_RYOKO = 3, 7, 12, 14  # (Subaru 19 must stay out of G358's party)

SCENE_START_FRAMES = 60  # frames for a step that fires on room arrival to take hold


# -- helpers --------------------------------------------------------------------------------------

def clear_point(s, point, fired):
    """A step that waits for "no active objects" at an event point: walk there; unless it fires at
    once, take the room's Gott Statue item (an untaken one counts as active), then clear the floor
    and come back (Story.finish_at_point). `fired()` is the step's flag."""
    s.goto_point(point)
    s.settle(SCENE_START_FRAMES)
    if fired():
        return
    if not s.finish_at_point(point, fired, f'point {point}'):
        raise StoryError(f'point {point}: its step did not fire with the room emptied')


def bbs_then_log_in(s, group, post, unlock_step):
    """Top page: read the BBS post that unlocks the group's area (its step `unlock_step`), then log
    in from the top page."""
    s.to_desktop()
    s.top_page()
    s.read_bbs(post)
    s.until(f'BBS {post[0]}/{post[1]} read', lambda: s.step_done(group, unlock_step))
    s.log_in()


def mail_then_log_in(s, group, mail, unlock_step):
    """Desktop: read the mail that unlocks the group's area (its step `unlock_step`), then log in."""
    s.to_desktop()
    s.read_mail(mail)
    s.until(f'mail {mail} read', lambda: s.step_done(group, unlock_step))
    s.log_in()


# -- G350-G354: the golden goblins (GOB4-1 to GOB4-5) -----------------------------------------------

# Group: (BBS post that opens the field, the field's words, the goblin's entry code (type 5))
GOBLIN_FIELDS = {
    350: ((28, 0), (130, 278, 151), 137),  # Detestable Elusive Sunny Demon: Stehoney X
    351: ((28, 1), (130, 278, 152), 138),  # Detestable Elusive Messenger: Jonue X
    352: ((28, 2), (130, 278, 153), 143),  # Detestable Elusive Scent: Zyan X
    353: ((28, 3), (130, 278, 154), 150),  # Detestable Elusive New Truth: Albert X
    354: ((28, 4), (130, 278, 155), 157),  # Detestable Elusive Gate: Martina X
}
GOBLIN_UNLOCK_STEP = 1  # BBS post read: the field's words, its gate mark, Lia Fail
GOBLIN_INTRO_STEP = 4  # the goblin's challenge on arrival


def golden_goblin(s, group):
    """Top page: the goblin's BBS post opens an Ω field. Lia Fail: the field; the golden goblin
    appears beside Kite and challenges him; once it is beaten, its reward (no scene sends Kite
    back)."""
    post, words, code = GOBLIN_FIELDS[group]
    bbs_then_log_in(s, group, post, GOBLIN_UNLOCK_STEP)
    to_town(s, LIA_FAIL)
    s.gate(words)
    s.play_scene(lambda: s.step_done(group, GOBLIN_INTRO_STEP) and s.hook['playerReady'] == 1,
                 'the goblin\'s challenge')
    s.defeat(lambda: s.done(group), f'the golden goblin ({code})', timeout=600)
    s.play_scene(lambda: False, 'the goblin\'s farewell')
    s.end_at_desktop()


def s350(s):
    """GOB4-1: Stehoney X in Detestable Elusive Sunny Demon."""
    golden_goblin(s, 350)


def s351(s):
    """GOB4-2: Jonue X in Detestable Elusive Messenger."""
    golden_goblin(s, 351)


def s352(s):
    """GOB4-3: Zyan X in Detestable Elusive Scent."""
    golden_goblin(s, 352)


def s353(s):
    """GOB4-4: Albert X in Detestable Elusive New Truth."""
    golden_goblin(s, 353)


def s354(s):
    """GOB4-5: Martina X in Detestable Elusive Gate (after the ending); the Gob Z reward."""
    golden_goblin(s, 354)


# -- G355-G357: member quests -----------------------------------------------------------------------

def s355(s):
    """MOON-3. Desktop: mail 262 opens Breezing Sage's Walkway (Σ). Fort Ouph, with Moonstone:
    point 2 (B2) his "other objective"; point 3 (B4): once nothing is left, he takes the Marine
    Spear and the room warps back to B1 (point 1), where he trades it to Aquamarine; back to Fort
    Ouph."""
    mail_then_log_in(s, 355, 262, 1)
    to_town(s, FORT_OUPH)
    s.invite(MOONSTONE)  # the gate refuses the words without him
    s.gate((264, 55, 65))
    s.enter_dungeon()
    s.goto_point(2)
    s.play_scene(lambda: s.step_done(355, 10) and s.hook['playerReady'] == 1, 'Moonstone at point 2')
    # Point 3's room is a statue room: its Gott Statue holds the Marine Spear (edit code E281), and
    # step 11 waits for it to be taken before Moonstone asks for it
    clear_point(s, 3, lambda: s.step_done(355, 11))
    # Point 3's scene warps to B1 room 0 (point 1): Aquamarine, then back to Fort Ouph
    s.play_scene(lambda: s.done(355), 'the trade with Aquamarine', timeout=600)
    s.end_at_desktop()


def s356(s):
    """MARLOWE-3. Desktop: mail 247 opens Collapsed Traveler's Fort (Ω). Lia Fail, with Marlo:
    points 1 and 2 (B4: his treasure boxes). The group finishes there; Kite leaves himself."""
    mail_then_log_in(s, 356, 247, 1)
    to_town(s, LIA_FAIL)
    s.invite(MARLO)
    s.gate((7, 279, 281))
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(356, 5) and s.hook['playerReady'] == 1, 'Marlo at point 1')
    s.goto_point(2)
    s.play_scene(lambda: s.done(356), 'Marlo\'s treasure boxes')
    # Optional: the room's boxes hold resurrection and power-up items (s.open_chest per box)
    s.end_at_desktop()


# G357's deliveries in order: event point, the marker its NPC stands on, the step it sets
RACHEL_DELIVERIES = (
    (2, 0, 8),  # B1: Taro hands over the Resurrect
    (4, 2, 11),  # B5: Jiro takes it and hands over his spare items
    (3, 1, 14),  # B3: Hanako takes them (5000 GP each) and the scene returns to Fort Ouph
)


def s357(s):
    """RACHEL-3. Desktop: mail 248 opens Nameless Pseudo Sea of Sand (Σ). Fort Ouph, with Rachel:
    point 1, then walk up to Taro (point 2, B1), Jiro (point 4, B5) and Hanako (point 3, B3); the
    last delivery returns to Fort Ouph."""
    mail_then_log_in(s, 357, 248, 1)
    to_town(s, FORT_OUPH)
    s.invite(RACHEL)
    s.gate((41, 280, 28))
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(357, 5) and s.hook['playerReady'] == 1, 'Rachel at point 1')
    for point, marker, step in RACHEL_DELIVERIES:
        s.goto_point(point)
        s.settle(SCENE_START_FRAMES)  # the NPC spawns on arrival
        s.goto_marker(marker)
        s.play_scene(lambda: s.step_done(357, step) or s.done(357), f'the delivery at point {point}', timeout=600)
    s.play_scene(lambda: s.done(357), 'back to Fort Ouph')
    s.end_at_desktop()


# -- G358: Crim (SIGN-08) ---------------------------------------------------------------------------

def s358(s):
    """SIGN-08. Top page: BBS 60/4 opens Obedient Someone's Knights (Ω). Lia Fail, without Subaru
    (the gate refuses the words while she is along): point 1 (B3); once nothing is left, Crim, item
    (4, 71), back to Lia Fail."""
    bbs_then_log_in(s, 358, (60, 4), 1)
    to_town(s, LIA_FAIL)
    s.gate((167, 137, 301))
    s.enter_dungeon()
    clear_point(s, 1, lambda: s.step_done(358, 7))
    s.play_scene(lambda: s.done(358), 'Crim', timeout=600)
    s.end_at_desktop()


# -- G359: Terajima Ryoko and BlackRose (RYOKO-03) --------------------------------------------------

# Raging Facing Mirrors Virgin: the event points in walking order. Each fork (2/3, 5/6, 8/9) counts
# only its first room for BlackRose's or Ryoko's way; any mix gives one of them two of three and
# completes the group (the reward differs).
RYOKO_POINTS = (1, 2, 4, 5, 7, 8, 10)
RYOKO_SCENE_STEP = 28  # point 10: cutscene 134, both leave the party, the room reloads
# The points with a scene, by the step it sets (a fork's room only counts the choice, silently)
RYOKO_POINT_STEPS = {1: 18, 4: 21, 7: 24, 10: RYOKO_SCENE_STEP}
GIFT_FIELD = (0, 13, 26)  # a plain field (no event area) to give the gifts in: members only walk with Kite in fields
RYOKO_REWARD_ROOM = 8  # B4 room 8: once nothing is left, the reward and back to Lia Fail


def s359(s):
    """RYOKO-03. The header needs friendship 1000 with Terajima Ryoko and BlackRose: Lia Fail's
    weapon shop and gifts in a field (tools/gifts.py). Desktop: mails 325 and 326 (both, before The
    World opens again) open Raging Facing Mirrors Virgin (Ω). Lia Fail, with both: the event points
    through its three forks to point 10 (cutscene 134), then B4 room 8: the reward, back to Lia
    Fail."""
    s.to_desktop()
    if not s.step_done(359, 0):
        # The header also needs friendship 1000 (the maximum) with both: gifts, as a player raises it
        if not (s.done(310) and s.done(266)):
            raise SidequestSkipped('its header needs G310 and G266 complete')
        s.log_in()
        to_town(s, LIA_FAIL)
        gifts.raise_friendship(s, LIA_FAIL, (TERAJIMA_RYOKO, BLACKROSE), GIFT_FIELD)
        s.to_desktop()
        s.until('the header (mails 325 and 326)', lambda: s.step_done(359, 0), 30)
    s.read_mail(325, 326)
    s.until('mails 325 and 326 read', lambda: s.step_done(359, 9))
    s.log_in()
    to_town(s, LIA_FAIL)
    s.invite(TERAJIMA_RYOKO, BLACKROSE)
    s.gate((122, 303, 302))
    s.enter_dungeon()
    for point in RYOKO_POINTS:
        s.goto_point(point)
        step = RYOKO_POINT_STEPS.get(point)
        s.play_scene(lambda: step is not None and s.step_done(359, step) and s.hook['playerReady'] == 1,
                     f'point {point}')
    s.until('the party leaves', lambda: s.step_done(359, RYOKO_SCENE_STEP))
    s.player_ready()
    s.goto_room(RYOKO_REWARD_ROOM)
    s.settle(SCENE_START_FRAMES)
    if not s.done(359):
        # A statue room (type 14): "no active objects" also waits for its Gott Statue to be emptied
        s.take_statue()
        s.settle(SCENE_START_FRAMES)
    if not s.done(359):
        s.clear_enemies(desc='the reward room', timeout=600)
        if not s.done(359):
            s.goto_room(RYOKO_REWARD_ROOM)
    s.play_scene(lambda: s.done(359), 'the reward, back to Lia Fail', timeout=600)
    s.end_at_desktop()


# -- G360: Mia (after the epilogue) -----------------------------------------------------------------

def s360(s):
    """MIA. Top page: BBS 61/1 brings mail 327, which opens Hidden Darkside Holy Ground (Ω). Lia
    Fail: Elk asks to come along. With Elk: point 1 (cutscene 135), point 2 (B7, cutscene 136),
    point 3 (B15): two enemies in turn (cutscene 137 between them); then cutscene 138, Mia's
    address and the group completes."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((61, 1))
    s.until('BBS 61/1 read', lambda: s.step_done(360, 1))
    s.to_desktop()  # step 1 shows a line on the top page (see the doc's unknowns)
    s.read_mail(327)
    s.until('mail 327 read', lambda: s.step_done(360, 2))
    s.log_in()
    to_town(s, LIA_FAIL)
    s.play_scene(lambda: s.step_done(360, 4) and s.hook['playerReady'] == 1, 'Elk')
    s.invite(ELK)
    s.gate((1, 304, 27))
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(360, 8) and s.hook['playerReady'] == 1, 'cutscene 135')
    s.goto_point(2)
    s.play_scene(lambda: s.step_done(360, 9) and s.hook['playerReady'] == 1, 'cutscene 136')
    s.goto_point(3)
    s.defeat(lambda: s.step_done(360, 12), 'the first form', timeout=600, point=3)
    s.defeat(lambda: s.step_done(360, 16), 'Mia', timeout=600, point=3)
    s.play_scene(lambda: s.done(360), 'cutscene 138', timeout=900)
    s.end_at_desktop()


# -- G361: Vol. 3's SIGN-6 carried over ----------------------------------------------------------------

def s361(s):
    """Vol3-SIGN06 completes by itself once Vol. 3's SIGN-6 (G264) is complete. Sub events of every
    volume run in every volume, so G264 is played here if the save lacks it: top page, BBS 59/0;
    Carmina Gadelica, Stalking Betrayed Nothingness (Λ, without Sora): point 1 (B3, cutscene 126),
    item (0, 80), back to Carmina Gadelica."""
    if not s.done(264):
        bbs_then_log_in(s, 264, (59, 0), 1)
        to_town(s, CARMINA_GADELICA)
        s.gate((161, 300, 38))
        s.enter_dungeon()
        s.goto_point(1)
        s.play_scene(lambda: s.done(264), 'cutscene 126, back to Carmina Gadelica', timeout=600)
        s.end_at_desktop()
    s.until('G361 follows G264', lambda: s.done(361), 60)


# Each group: the main group whose kept save a run starts from (the earliest one after which the
# group can be played; G354 opens after G313, but the epilogue's desktop and Mac Anu locks come
# first, so it starts from G315), and its scenario
SIDEQUESTS = {
    350: (304, s350), 351: (304, s351), 352: (310, s352), 353: (310, s353), 354: (315, s354),
    355: (304, s355), 356: (310, s356), 357: (310, s357), 358: (310, s358), 359: (310, s359),
    360: (315, s360), 361: (300, s361),
}

# Sub events of earlier volumes (and within Vol. 4) each group's header also needs complete
REQUIRES = {
    350: (254,), 351: (350,), 352: (351,), 353: (352,), 354: (353,),
    355: (261,), 356: (256,), 357: (257,), 358: (), 359: (266,), 360: (), 361: (264,),
}


def missing_requirements(s, group):
    """The prerequisite sub events `group` still lacks in the running game (empty when it can start)."""
    return [g for g in REQUIRES[group] if not s.done(g)]
