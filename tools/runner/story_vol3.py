"""Vol. 3 story scenarios for tools/pcsx2_test.py --test story (see docs/walkthrough_vol3.md).

Same conventions as tools/story_vol1.py and story_vol2.py, whose actions these use: one function
per main event group, every group starts and ends on the desktop, and the runner saves after each
one (vol3_gNNN.psu). Group 200 is the volume change from Vol. 2.
"""
import story_vol1
import story_vol2
from story_vol1 import BLACKROSE, PIROS, SCENE_WORLD
from story_vol2 import answer_clear_prompt, dungeon_points

MAC_ANU, CARMINA_GADELICA, FORT_OUPH = 0, 2, 3  # towns (servers)
BALMUNG = 6


def to_town(s, town):
    """Chaos Gate "Other Servers" to town's server, unless Kite is already there (the gate refuses
    the server it is on). Area events check the area as entered from its own server's gate, so a
    group changes server before gating too."""
    s.player_ready()
    serial = s.hook['sceneSerial']
    if s.cmd('change_server', town) == 1:
        s.until(f'server {town}', lambda: s.hook['sceneSerial'] != serial and s.hook['scene'] == SCENE_WORLD)


def g200(s):
    """Vol. 2's clear-data prompt: on to Vol. 3. G201's first step (cutscenes 52/53, mails 48/323)
    runs at once."""
    answer_clear_prompt(s, 3)


def g201(s):
    """Desktop: The World stays locked until news 19 is read. Logging in plays cutscene 54 (mail
    50)."""
    s.to_desktop()
    s.read_news(19)
    s.until('news 19 read', lambda: s.step_done(201, 2))
    s.log_in()
    s.play_scene(lambda: s.done(201), 'cutscene 54')


def g202(s):
    """Desktop: mail 50. Mac Anu: Mistral waits; the scene moves Kite to Carmina Gadelica, cutscene
    55, mails 51/52."""
    s.to_desktop()
    s.read_mail(50)
    s.until('mail 50 read', lambda: s.step_done(202, 2))
    s.log_in()
    to_town(s, MAC_ANU)
    s.play_scene(lambda: s.done(202), 'Mistral', timeout=600)


def g203(s):
    """Desktop: mails 52 and 51. Top page: BBS 8/7 opens Fort Ouph and Chatting Snaring Twins
    (protected). Dungeon points 1-4, then 5: Balmung and a scene enemy; once it is beaten, cutscene
    56; point 6: cutscene 57, key item 44, back to Fort Ouph, mail 53."""
    s.to_desktop()
    s.read_mail(52, 51)
    s.until('mails 51 and 52 read', lambda: s.step_done(203, 1) and s.step_done(203, 2))
    s.top_page()
    s.read_bbs((8, 7))
    s.until('the BBS step', lambda: s.step_done(203, 3))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(203, 4) and s.hook['playerReady'] == 1, 'Fort Ouph')
    s.gate((68, 75, 82))
    s.enter_dungeon()
    for point in (1, 2, 3, 4):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.goto_point(5)
    s.play_scene(lambda: s.step_done(203, 13), 'Balmung')
    s.defeat(lambda: s.step_done(203, 14) or s.done(203), 'the scene enemy', point=5)
    # Balmung can carry the party on to point 6's scene, which ends the group
    s.play_scene(lambda: s.done(203), 'after the fight')
    if not s.done(203):
        s.leave_floor()  # point 6's scene ends the dungeon
        s.goto_point(6)
    s.play_scene(lambda: s.done(203), 'back to Fort Ouph', timeout=600)


def g204(s):
    """Desktop: mail 53. Mac Anu, alone: Hidden Forbidden Holy Ground. Entering the cathedral plays
    cutscene 58 and sends Kite back to Mac Anu (mail 54)."""
    s.to_desktop()
    s.read_mail(53)
    s.until('mail 53 read', lambda: s.step_done(204, 1))
    s.log_in()
    to_town(s, MAC_ANU)
    s.play_scene(lambda: s.step_done(204, 3) and s.hook['playerReady'] == 1, 'Mac Anu')
    s.gate((1, 14, 27))  # alone: the event blocks the words while anyone is along
    s.play_scene(lambda: s.step_done(204, 8) and s.hook['playerReady'] == 1, 'Hidden Forbidden Holy Ground')
    s.enter_dungeon()  # the field's door leads into the cathedral (block 1), where cutscene 58 plays
    s.play_scene(lambda: s.done(204), 'the cathedral', timeout=600)


def g205(s):
    """Desktop: mail 54 (its reply is optional). Fort Ouph: Wiseman gives key item 14 and mail 64."""
    s.to_desktop()
    s.read_mail(54)
    s.until('mail 54 read', lambda: s.step_done(205, 2))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.done(205), 'Wiseman')


def back_in_town(s):
    """True once a story's return to town has handed control back."""
    return s.hook['scene'] == SCENE_WORLD and s.hook['playerReady'] == 1


def g206(s):
    """Desktop: mail 64 opens Pulsating Truth's Core. There, a scene enemy at marker 1; once it is
    beaten, item (12, 6) and back to Carmina Gadelica. Fort Ouph, alone: Tested Quicksilver
    Valkyrie, built as a dungeon: its down stairs lead into dungeon 1, where point 1 has Helba and
    a magic portal; once nothing is left, back to Fort Ouph, mails 61/65."""
    s.to_desktop()
    s.read_mail(64)
    s.until('mail 64 read', lambda: s.step_done(206, 1))
    s.log_in()
    to_town(s, CARMINA_GADELICA)  # the events check the area as entered from its own server
    s.gate((48, 298, 67))
    s.play_scene(lambda: s.step_done(206, 3), "Truth's Core")
    s.defeat(lambda: s.step_done(206, 4), 'the scene enemy')
    s.play_scene(lambda: back_in_town(s), 'back to Carmina Gadelica', timeout=600)
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(206, 6) and s.hook['playerReady'] == 1, 'Fort Ouph')
    s.gate((69, 76, 83))  # alone: the event blocks the words while anyone is along
    s.leave_floor()
    s.take_stairs(up=False)
    s.floor = 0
    s.goto_point(1)
    s.defeat(lambda: s.step_done(206, 11) or s.done(206), 'the event portal', point=1)
    s.play_scene(lambda: s.done(206), 'back to Fort Ouph', timeout=600)


def g207(s):
    """Desktop: mail 61. Fort Ouph: key item 14. With BlackRose, Turbulent Distrusting Ice Wall
    (protected). Dungeon point 1; its room leads out to field 4: a boss, cutscenes 66/59; once it
    is gone, back to Fort Ouph, cutscene 60."""
    s.to_desktop()
    s.read_mail(61)
    s.until('mail 61 read', lambda: s.step_done(207, 1))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(207, 3) and s.hook['playerReady'] == 1, 'Fort Ouph')
    s.invite(BLACKROSE)
    s.gate((70, 77, 84))
    s.enter_dungeon()
    s.leave_floor()  # point 1's boss scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(207, 11), 'the boss', timeout=600, point=1)
    s.play_scene(lambda: s.done(207), 'back to Fort Ouph', timeout=600)


def g208(s):
    """Desktop: The World stays locked until news 20, 21 and 22 are read. Logging in plays
    cutscene 61 (mail 66)."""
    s.to_desktop()
    s.read_news(20, 21, 22)
    s.until('the news read', lambda: s.step_done(208, 3))
    s.log_in()
    s.play_scene(lambda: s.done(208), 'cutscene 61')


def g209(s):
    """Desktop: mail 66. Fort Ouph: Balmung waits at marker 7; walking up to him gives key item 15
    and opens Rising Implacable Sipping Bug (protected). With him, dungeon point 1, then 2: a scene
    enemy; once it is beaten, back to Fort Ouph."""
    s.to_desktop()
    s.read_mail(66)
    s.until('mail 66 read', lambda: s.step_done(209, 1))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(209, 4) and s.hook['playerReady'] == 1, 'Fort Ouph')
    s.goto_marker(7)
    s.play_scene(lambda: s.step_done(209, 5) and s.hook['playerReady'] == 1, 'Balmung')
    s.invite(BALMUNG)
    s.gate((71, 78, 85))
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: False, 'point 1')
    s.leave_floor()  # point 2's scene ends the dungeon
    s.goto_point(2)
    s.defeat(lambda: s.step_done(209, 16), 'the scene enemy', point=2)
    s.play_scene(lambda: s.done(209), 'back to Fort Ouph', timeout=600)


def g210(s):
    """Fort Ouph: Piros waits. With him, Dying Windmill's Neigh: dungeon point 1 sends Kite back to
    Fort Ouph with mail 72, and reading it on the desktop completes the group."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(210, 2) and s.hook['playerReady'] == 1, 'Piros')
    s.invite(PIROS)
    s.gate((44, 235, 236))
    s.enter_dungeon()
    s.leave_floor()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(210, 6) and back_in_town(s), 'back to Fort Ouph', timeout=600)
    s.end_at_desktop()
    s.read_mail(72)
    s.until('mail 72 read', lambda: s.done(210))


def g211(s):
    """Fort Ouph, then Carmina Gadelica: Balmung and BlackRose make up. With both, Merciless
    Grieving Furnace: the room with point 2 has a door out of the dungeon to field 10, where a boss
    waits (cutscene 62); once it is gone, cutscene 74 and back to Carmina Gadelica, mail 67."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(211, 2) and s.hook['playerReady'] == 1, 'Fort Ouph')
    to_town(s, CARMINA_GADELICA)
    s.play_scene(lambda: s.step_done(211, 4) and s.hook['playerReady'] == 1, 'Balmung and BlackRose')
    s.invite(BALMUNG, BLACKROSE)
    s.gate((43, 53, 62))
    s.enter_dungeon()
    s.leave_floor()  # the boss's field ends the dungeon
    s.goto_point(2)
    s.defeat(lambda: s.step_done(211, 13), 'the boss', timeout=600, point=2)
    s.play_scene(lambda: s.done(211), 'back to Carmina Gadelica', timeout=600)


def g212(s):
    """Desktop: mail 67. Top page: logging in stays locked until BBS 19/8 is read. Carmina
    Gadelica: BlackRose. With her, Pulsating Truth's Core: the arrival scene sends Kite back to
    Carmina Gadelica, cutscene 63, and opens Sorrowful Sweltering Arena."""
    s.to_desktop()
    s.read_mail(67)
    s.until('mail 67 read', lambda: s.step_done(212, 1))
    s.top_page()
    s.read_bbs((19, 8))
    s.until('the BBS step', lambda: s.step_done(212, 4))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.play_scene(lambda: s.step_done(212, 7) and s.hook['playerReady'] == 1, 'BlackRose')
    s.invite(BLACKROSE)
    s.gate((48, 298, 67))
    s.play_scene(lambda: s.done(212), 'back to Carmina Gadelica', timeout=600)


def g213(s):
    """Fort Ouph. With BlackRose, Sorrowful Sweltering Arena. Dungeon point 1: Helba and scene
    enemies; once they are beaten, back to Fort Ouph, mail 68."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.player_ready()
    s.invite(BLACKROSE)
    s.gate((72, 79, 86))
    s.enter_dungeon()
    s.leave_floor()  # point 1's scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(213, 14) or s.done(213), 'the scene enemies', point=1)
    s.play_scene(lambda: s.done(213), 'back to Fort Ouph', timeout=600)


def g214(s):
    """Top page: BBS 23/1 opens Fleeting Fallow Chaos (protected). Dungeon point 1 spawns a magic
    portal; once nothing is left, back to Fort Ouph."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((23, 1))
    s.until('the BBS step', lambda: s.step_done(214, 2))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate((73, 80, 87))
    s.enter_dungeon()
    s.leave_floor()
    s.goto_point(1)
    s.defeat(lambda: s.done(214), 'the event portal', point=1)
    s.play_scene(lambda: s.done(214), 'back to Fort Ouph', timeout=600)


def g215(s):
    """Top page: BBS 3/6 opens Resonating False Grasslands (protected). Dungeon point 1: key item
    45, back to Fort Ouph, mail 69."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((3, 6))
    s.until('the BBS step', lambda: s.step_done(215, 1))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate((74, 81, 88))
    dungeon_points(s, (1,), 215, 'back to Fort Ouph')


def g216(s):
    """Desktop: mail 69. Carmina Gadelica, then Pulsating Truth's Core: Balmung, Wiseman, BlackRose
    and Helba; the scene sends Kite back to Carmina Gadelica."""
    s.to_desktop()
    s.read_mail(69)
    s.until('mail 69 read', lambda: s.step_done(216, 1))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.play_scene(lambda: s.step_done(216, 3) and s.hook['playerReady'] == 1, 'Carmina Gadelica')
    s.gate((48, 298, 67))
    s.play_scene(lambda: s.done(216), 'back to Carmina Gadelica', timeout=600)


def g217(s):
    """Top page: BBS 22/1-3. Carmina Gadelica: Elk's scene (mails 70/321)."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((22, 1), (22, 2), (22, 3))
    s.until('the BBS step', lambda: s.step_done(217, 2))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.play_scene(lambda: s.done(217), 'Elk')


def g218(s):
    """Desktop: mail 70. Pulsating Truth's Core: the scene sends Kite back to Carmina Gadelica.
    Fort Ouph, with BlackRose: Chatting Snaring Twins. Dungeon points 1, then 5, whose scene moves
    to field 5: a boss, cutscene 64; once it is gone the game returns to the desktop, where the
    ending (G219) plays and the game asks to save the clear data."""
    s.to_desktop()
    s.read_mail(70)
    s.until('mail 70 read', lambda: s.step_done(218, 1))
    s.log_in()
    to_town(s, CARMINA_GADELICA)
    s.gate((48, 298, 67))
    s.play_scene(lambda: s.step_done(218, 3) and back_in_town(s), 'back to Carmina Gadelica', timeout=600)
    to_town(s, FORT_OUPH)
    s.invite(BLACKROSE)
    s.gate((68, 75, 82))
    s.enter_dungeon()
    s.goto_point(1)
    s.play_scene(lambda: False, 'point 1')
    s.leave_floor()  # point 5's scene ends the dungeon
    s.goto_point(5)
    s.defeat(lambda: s.done(218), 'the boss', timeout=900, point=5)
    s.until('back at the desktop', lambda: s.done(218), 900)
    # The desktop arrival plays the ending (group 219: cutscenes 70/65 and the Vol. 3 clear)
    s.until('the ending', lambda: s.done(219), 900)


SCENARIOS = {200: g200, 201: g201, 202: g202, 203: g203, 204: g204, 205: g205, 206: g206, 207: g207, 208: g208,
             209: g209, 210: g210, 211: g211, 212: g212, 213: g213, 214: g214, 215: g215, 216: g216, 217: g217,
             218: g218}
VOLUME_ENDS = {**story_vol2.VOLUME_ENDS, 218: 'Vol. 3 cleared: the game asks to save the clear data'}
# Between Vol. 2's and Vol. 3's main events, and the Vol. 3 ending (219), which G218's return to
# the desktop plays
NO_SCENARIO = tuple(range(117, 200)) + (219,)


def run(story, first, last):
    """All three volumes' scenarios, in group order (each volume's last group runs into the next
    volume's prompt group)."""
    scenarios = {**story_vol1.SCENARIOS, **story_vol2.SCENARIOS, **SCENARIOS}
    no_scenario = set(story_vol1.NO_SCENARIO) | set(story_vol2.NO_SCENARIO) | set(NO_SCENARIO)
    return story_vol1.run(story, first, last, scenarios, no_scenario, VOLUME_ENDS)
