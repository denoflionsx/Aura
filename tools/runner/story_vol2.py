"""Vol. 2 story scenarios for tools/pcsx2_test.py --test story (see docs/walkthrough_vol2.md).

Same conventions as tools/story_vol1.py, whose Story actions these use: one function per main
event group, every group starts and ends on the desktop, and the runner saves after each one
(vol2_gNNN.psu). Group 100 is the volume change: Vol. 1's ending asks to save the clear data, and
answering it converts the game to Vol. 2.
"""
import story_vol1
from story_vol1 import BLACKROSE, DUN_LOIREAG, ELK, MIA, MISTRAL, PIROS, SCENE_DESKTOP, SCENE_WORLD, TARGET_ITEM_SHOP

CLEAR_PROMPT = 8  # desktop menu: "Data Flag for .hack//<volume>. Save?" (ccDtMenu::SaveSelMenu)
CARMINA_GADELICA = 2  # the Λ server's town
CARMINA_ITEM_SHOP = 11  # its item shop's target code (type 8)


def answer_clear_prompt(s, volume):
    """A volume's ending stops on the clear-data save prompt. Answer No (the runner keeps its own
    save after this group instead): the game moves to the next volume, converts the save (that
    volume's group 100 * (volume - 1)) and plays its opening, ending on the desktop."""
    s.until('the clear-data prompt', lambda: s.hook['dtMenuId'] == CLEAR_PROMPT, 900)
    while s.hook['dtMenuId'] == CLEAR_PROMPT:
        s.tap(s.hook['padCancel'])
        s.settle(10)
    s.until(f'Vol. {volume}', lambda: s.hook['volume'] == volume and s.done(100 * (volume - 1)), 600)
    s.until(f'the Vol. {volume} desktop', lambda: s.hook['scene'] == SCENE_DESKTOP and s.hook['desktopIdle'] == 1, 900)


def answer_final_prompt(s):
    """The last volume's ending also asks to save the clear data, but there is no next volume: the
    prompt closes and the desktop carries on in the same volume."""
    s.until('the clear-data prompt', lambda: s.hook['dtMenuId'] == CLEAR_PROMPT, 900)
    while s.hook['dtMenuId'] == CLEAR_PROMPT:
        s.tap(s.hook['padCancel'])
        s.settle(10)
    s.desktop_idle()


def g100(s):
    """Vol. 1's clear-data prompt: on to Vol. 2. G101's first step (cutscenes 23/24, mail 25) runs
    at once."""
    answer_clear_prompt(s, 2)


def g101(s):
    """Desktop: mail 25. Dun Loireag: BlackRose waits and the event unlocks Chosen Hopeless
    Nothingness. With her in the party, its dungeon's points 2 to 7; point 7 sends the party back
    to Dun Loireag, where the bracelet changes (key item 60 to 69) and mails 31/32 arrive."""
    s.to_desktop()
    s.read_mail(25)
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(101, 13) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.gate((12, 25, 38))
    s.enter_dungeon()
    for point in (2, 3, 4, 5, 6):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()  # point 7's scene ends the dungeon
    s.goto_point(7)
    s.play_scene(lambda: s.done(101), 'back to Dun Loireag', timeout=600)


def g102(s):
    """Desktop: mail 32 gives Soaring Sky Bounded Abyss. Arriving in the field sends Kite back to
    Dun Loireag, where cutscene 27 plays and mail 33 arrives."""
    s.to_desktop()
    s.read_mail(32)
    s.until('mail 32 read', lambda: s.step_done(102, 3))
    s.log_in()
    s.gate((39, 49, 297))
    s.play_scene(lambda: s.done(102), 'back to Dun Loireag')


def g103(s):
    """Desktop: mail 33 opens the Λ server. Carmina Gadelica: the arrival scene, then the item
    shop (target 8, code 11) gives key item 15 and the gate mark on Dolorous Evil-eyed Widow."""
    s.to_desktop()
    s.read_mail(33)
    s.until('mail 33 read', lambda: s.step_done(103, 1))
    s.log_in()
    s.change_server(CARMINA_GADELICA)
    s.play_scene(lambda: s.step_done(103, 4) and s.hook['playerReady'] == 1, 'Carmina Gadelica')
    s.talk(CARMINA_ITEM_SHOP, TARGET_ITEM_SHOP)
    s.play_scene(lambda: s.done(103), 'the item shop')


def g104(s):
    """Top page: BBS 3/2. Carmina Gadelica: Mia and Elk wait; with both in the party, Dolorous
    Evil-eyed Widow (protected: the gate hack menu). Dungeon points 2, then 1, where a magic portal
    brings a Data Bug; once it is drained the party returns to Carmina Gadelica."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((3, 2))
    s.until('the BBS step', lambda: s.step_done(104, 1))
    s.log_in()
    s.play_scene(lambda: s.step_done(104, 3) and s.hook['playerReady'] == 1, 'Mia and Elk')
    s.invite(MIA, ELK)
    s.gate((40, 50, 59))
    s.enter_dungeon()
    s.goto_point(2)
    s.play_scene(lambda: False, 'point 2')
    s.leave_floor()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(104, 11), 'point 1')
    # The point's portal brings a Data Bug: only a Data Drain beats it
    s.defeat(lambda: s.step_done(104, 12) or s.done(104), 'the Data Bug', point=1)
    s.play_scene(lambda: s.done(104), 'back to Carmina Gadelica')


def g105(s):
    """Top page: BBS 5/3. With a party member (any of them has lines; BlackRose here), Nameless
    Seeker's Prairie (protected). Dungeon points 2, then 1: Sheraton and a magic portal; once
    nothing is left, back to Carmina Gadelica and mail 34."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((5, 3))
    s.until('the BBS step', lambda: s.step_done(105, 1))
    s.log_in()
    s.player_ready()
    s.invite(BLACKROSE)
    s.gate((41, 51, 60))
    s.enter_dungeon()
    s.goto_point(2)
    s.play_scene(lambda: False, 'point 2')
    s.leave_floor()
    s.goto_point(1)
    s.play_scene(lambda: s.step_done(105, 4), 'Sheraton')
    # Drains what a drain beats, attacks the rest, and opens the point's portal
    s.defeat(lambda: s.step_done(105, 15) or s.done(105), 'the event portal', point=1)
    s.play_scene(lambda: s.done(105), 'back to Carmina Gadelica')


def g106(s):
    """Desktop: mail 34. Logging in to Carmina Gadelica plays a short scene; mails 35/36 and the
    gate mark on Pulsating Worst Core follow."""
    s.to_desktop()
    s.read_mail(34)
    s.until('mail 34 read', lambda: s.step_done(106, 3))
    s.log_in()
    s.play_scene(lambda: s.done(106), 'Carmina Gadelica')


def g107(s):
    """Desktop: mails 35 and 36. Carmina Gadelica: BlackRose waits (key item 12). With her,
    Resurrecting Confused Judgment (protected). Dungeon points 4, 1, 2 (cutscenes 28, 29), then 3:
    a boss; once it is gone, cutscenes 36/38 and back to Carmina Gadelica, where Lios has shut the
    server down. Gate Out: on the top page only "back" works, which completes the group."""
    s.to_desktop()
    s.read_mail(35, 36)
    s.until('mail 35 read', lambda: s.step_done(107, 4))
    s.log_in()
    s.play_scene(lambda: s.step_done(107, 7) and s.hook['playerReady'] == 1, 'BlackRose')
    s.invite(BLACKROSE)
    s.gate((42, 52, 61))
    s.enter_dungeon()
    for point in (4, 1, 2):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()  # point 3's boss scene ends the dungeon
    s.goto_point(3)
    s.defeat(lambda: s.step_done(107, 20), 'the boss', timeout=600, point=3)
    s.play_scene(lambda: s.step_done(107, 24) and s.hook['scene'] == SCENE_WORLD and s.hook['playerReady'] == 1,
                 'back to Carmina Gadelica', timeout=600)
    s.gate_out()
    s.until('the top page scene', lambda: s.step_done(107, 26))
    s.top_page_back()


def g108(s):
    """Desktop: mail 38. Carmina Gadelica: Mistral asks to come along (six event NPCs there only
    talk). With her, Merciless Grieving Furnace. Dungeon points 4, 1, then 2: a boss; once it is
    gone, cutscene 30, Helba (cutscene 49) and back to Carmina Gadelica with item (12, 21)."""
    s.to_desktop()
    s.read_mail(38)
    s.until('mail 38 read', lambda: s.step_done(108, 1))
    s.log_in()
    s.play_scene(lambda: s.step_done(108, 7) and s.hook['playerReady'] == 1, 'Mistral')
    s.invite(MISTRAL)
    s.gate((43, 53, 62))
    s.enter_dungeon()
    for point in (4, 1):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()  # point 2's boss scene ends the dungeon
    s.goto_point(2)
    s.defeat(lambda: s.step_done(108, 23), 'the boss', timeout=600, point=2)
    s.play_scene(lambda: s.done(108), 'Helba, then Carmina Gadelica', timeout=600)


def dungeon_points(s, points, group, desc):
    """Enter the field's dungeon and walk its event points in order; the last point's scene sends
    the party back to town (clearing each floor's portals first)."""
    s.enter_dungeon()
    for point in points[:-1]:
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()
    s.goto_point(points[-1])
    s.finish_at_point(points[-1], lambda: s.done(group), desc)


def g109(s):
    """Desktop: mail 118. With Piros, Shapeless Haunted Holy Ground. Dungeon points 2, then 1: Mia;
    back to Carmina Gadelica and mail 39."""
    s.to_desktop()
    s.read_mail(118)
    s.until('mail 118 read', lambda: s.step_done(109, 1))
    s.log_in()
    s.player_ready()
    s.invite(PIROS)
    s.gate((174, 15, 27))
    dungeon_points(s, (2, 1), 109, 'Mia')


def g110(s):
    """Desktop: mail 39. Top page: BBS 13/2. Carmina Gadelica: BlackRose's scene on arrival."""
    s.to_desktop()
    s.read_mail(39)
    s.until('mail 39 read', lambda: s.step_done(110, 1))
    s.top_page()
    s.read_bbs((13, 2))
    s.until('the BBS step', lambda: s.step_done(110, 3))
    s.log_in()
    s.play_scene(lambda: s.done(110), 'BlackRose')


def g111(s):
    """Desktop: mail 41. Carmina Gadelica: the arrival scene. Dying Madness Haunted Land
    (protected); its events are in the area's dungeon 1: points 2, then 1 (Balmung, key item 43);
    back to Carmina Gadelica, mails 40/42."""
    s.to_desktop()
    s.read_mail(41)
    s.until('mail 41 read', lambda: s.step_done(111, 1))
    s.log_in()
    s.play_scene(lambda: s.step_done(111, 3) and s.hook['playerReady'] == 1, 'Carmina Gadelica')
    s.invite(BLACKROSE)
    s.gate((44, 54, 63))
    # The area is built as a dungeon: its first part stands in for the field, and its down
    # stairs lead into dungeon 1, where the events are
    s.leave_floor()
    s.take_stairs(up=False)
    s.floor = 0
    s.goto_point(2)
    s.play_scene(lambda: False, 'point 2')
    s.leave_floor()
    s.goto_point(1)
    s.play_scene(lambda: s.done(111), 'Balmung', timeout=600)


def g112(s):
    """Desktop: mail 40. With BlackRose, Dazzling Sage's Arctic. Dungeon points 2, then 1:
    Wiseman; back to Carmina Gadelica, mail 43."""
    s.to_desktop()
    s.read_mail(40)
    s.until('mail 40 read', lambda: s.step_done(112, 1))
    s.log_in()
    s.play_scene(lambda: s.step_done(112, 3) and s.hook['playerReady'] == 1, 'Carmina Gadelica')
    s.invite(BLACKROSE)
    s.gate((45, 55, 64))
    dungeon_points(s, (2, 1), 112, 'Wiseman')


def g113(s):
    """Desktop: mail 43. With BlackRose, Blooming Promised Walkway (protected). Dungeon points 2,
    then 1, where a magic portal opens; once nothing is left, key item 62 and back to Carmina
    Gadelica, where Balmung waits. Then Dazzling Sage's Arctic again: points 2, then 1, where
    Wiseman takes the item and gives (2, 81). Back to Carmina Gadelica, mails 44/45."""
    s.to_desktop()
    s.read_mail(43)
    s.until('mail 43 read', lambda: s.step_done(113, 1))
    s.log_in()
    s.play_scene(lambda: s.step_done(113, 3) and s.hook['playerReady'] == 1, 'Carmina Gadelica')
    s.invite(BLACKROSE)
    s.gate((46, 56, 65))
    s.enter_dungeon()
    s.goto_point(2)
    s.play_scene(lambda: False, 'point 2')
    s.leave_floor()
    s.goto_point(1)
    s.defeat(lambda: s.step_done(113, 11), 'the event portal', point=1)
    s.play_scene(lambda: s.step_done(113, 13) and s.hook['scene'] == SCENE_WORLD and s.hook['playerReady'] == 1,
                 'Balmung in Carmina Gadelica', timeout=600)
    s.invite(BLACKROSE)
    s.gate((45, 55, 64))
    dungeon_points(s, (2, 1), 113, 'Wiseman')


def g114(s):
    """Desktop: mail 44. Top page: BBS 3/5. Carmina Gadelica: BlackRose waits. With her,
    Scattering Fossil's Milestone. Dungeon points 2, then 1; back to Carmina Gadelica, with
    Pulsating Worst Core's keywords."""
    s.to_desktop()
    s.read_mail(44)
    s.until('mail 44 read', lambda: s.step_done(114, 1))
    s.top_page()
    s.read_bbs((3, 5))
    s.until('the BBS step', lambda: s.step_done(114, 2))
    s.log_in()
    s.play_scene(lambda: s.step_done(114, 4) and s.hook['playerReady'] == 1, 'BlackRose')
    s.invite(BLACKROSE)
    s.gate((47, 57, 66))
    dungeon_points(s, (2, 1), 114, 'back to Carmina Gadelica')


# Pulsating Truth's Core's event NPCs (type 3): the six who must all be talked to
TRUTHS_CORE_NPCS = (105, 140, 107, 103, 106, 104)
TARGET_NPC = 3


def g115(s):
    """Carmina Gadelica: Balmung, key item 16. With BlackRose, Pulsating Worst Core (protected).
    Dungeon points 1, 3, then 2, which leads to Pulsating Truth's Core (field 13): talk to all six
    there, then the boss in field 3. Once it is gone, cutscenes 31-33 and 43 and the game returns to
    the desktop, where the ending (G116) plays and the game asks to save the clear data."""
    s.to_desktop()
    s.log_in()
    s.play_scene(lambda: s.step_done(115, 2) and s.hook['playerReady'] == 1, 'Balmung')
    s.invite(BLACKROSE)
    s.gate((48, 58, 67))
    s.enter_dungeon()
    for point in (1, 3):
        s.goto_point(point)
        s.play_scene(lambda: False, f'point {point}')
    s.leave_floor()
    s.goto_point(2)
    s.play_scene(lambda: s.step_done(115, 14) and s.hook['playerReady'] == 1, "Pulsating Truth's Core", timeout=600)
    for code in TRUTHS_CORE_NPCS:
        # Each talk repeats (a later one only replays its lines) and marks its own event status
        s.talk(code, TARGET_NPC)
        s.play_scene(lambda: False, f'NPC {code}')
    s.play_scene(lambda: s.step_done(115, 21), 'all six talked to', timeout=600)
    s.defeat(lambda: s.step_done(115, 24), 'the boss', timeout=900)
    s.until('back at the desktop', lambda: s.done(115), 900)
    # The desktop arrival plays the ending (group 116: cutscenes 45/34/35 and the Vol. 2 clear)
    s.until('the ending', lambda: s.done(116), 900)


SCENARIOS = {100: g100, 101: g101, 102: g102, 103: g103, 104: g104, 105: g105, 106: g106, 107: g107, 108: g108,
             109: g109, 110: g110, 111: g111, 112: g112, 113: g113, 114: g114, 115: g115}
# Groups whose ending stops on the game's clear-data save prompt: no log out and no save
VOLUME_ENDS = {
    story_vol1.LAST_GROUP: 'Vol. 1 cleared: the game asks to save the clear data (G100 answers it)',
    115: 'Vol. 2 cleared: the game asks to save the clear data (G200 answers it)',
}
# Between the volumes' main events (Vol. 1 sub events and the unused range), and the Vol. 2 ending
# (116), which G115's return to the desktop plays
NO_SCENARIO = tuple(range(31, 100)) + (116,)


def run(story, first, last):
    """Both volumes' scenarios, in group order (Vol. 1's G30 runs into G100's prompt)."""
    return story_vol1.run(story, first, last, {**story_vol1.SCENARIOS, **SCENARIOS},
                          set(story_vol1.NO_SCENARIO) | set(NO_SCENARIO), VOLUME_ENDS)
