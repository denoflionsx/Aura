"""Vol. 4 story scenarios for tools/pcsx2_test.py --test story (see docs/walkthrough_vol4.md).

Same conventions as tools/story_vol1.py to story_vol3.py, whose actions these use: one function
per main event group, every group starts and ends on the desktop, and the runner saves after each
one (vol4_gNNN.psu). Group 300 is the volume change from Vol. 3. Vol. 4 is the last volume: its
ending's clear-data prompt converts nothing, and the epilogue (G315) follows on the same desktop.
"""
import story_vol1
import story_vol2
import story_vol3
from story_vol1 import BLACKROSE, ORCA, PIROS
from story_vol2 import TARGET_NPC, answer_clear_prompt, answer_final_prompt, dungeon_points
from story_vol3 import BALMUNG, FORT_OUPH, MAC_ANU, to_town

LIA_FAIL = 4  # the Ω server's town


def g300(s):
    """Vol. 3's clear-data prompt: on to Vol. 4. G301's first step (cutscenes 77/78, mails
    74/75/372) runs at once."""
    answer_clear_prompt(s, 4)


def g301(s):
    """Desktop: only the mailer works until mails 74 and 75 are read; they open Lia Fail. Fort
    Ouph: Elk asks about Mia. Lia Fail is overrun (Helba, BlackRose, Balmung) until Helba warps
    everyone to the real Lia Fail, where Wiseman joins them; the group completes at once."""
    s.to_desktop()
    s.read_mail(74, 75)
    s.until('mails 74 and 75 read', lambda: s.step_done(301, 4))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.play_scene(lambda: s.step_done(301, 6) and s.hook['playerReady'] == 1, 'Elk')
    to_town(s, LIA_FAIL)  # while event status 51 is set this is the overrun Lia Fail
    s.play_scene(lambda: s.done(301), 'Helba', timeout=600)


def g302(s):
    """Lia Fail: Bigoted Snowflake's Capsule (protected). Dungeon point 1: a scene enemy; once it
    is beaten, back to Lia Fail, mail 82."""
    s.to_desktop()
    s.log_in()
    to_town(s, LIA_FAIL)
    s.gate((89, 98, 107))
    s.enter_dungeon()
    s.leave_floor()  # point 1's scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(302, 3) or s.done(302), 'the scene enemy', point=1)
    s.play_scene(lambda: s.done(302), 'back to Lia Fail', timeout=600)


def g303(s):
    """Desktop: The World stays locked until news 28 is read. Lia Fail: BlackRose and an NPC;
    talking to the NPC opens Screaming Wind Sand's Fate Castle."""
    s.to_desktop()
    s.read_news(28)
    s.until('news 28 read', lambda: s.step_done(303, 3))
    s.log_in()
    to_town(s, LIA_FAIL)
    s.play_scene(lambda: s.step_done(303, 6) and s.hook['playerReady'] == 1, 'BlackRose')
    s.talk(104, TARGET_NPC)
    s.play_scene(lambda: s.done(303), 'the NPC')


def g304(s):
    """Fort Ouph. With BlackRose, Screaming Wind Sand's Fate Castle (protected). Dungeon points 1-6;
    point 6: key item 46, back to Fort Ouph, where Elk sends mail 249."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.player_ready()
    s.invite(BLACKROSE)
    s.gate((90, 99, 108))
    dungeon_points(s, (1, 2, 3, 4, 5, 6), 304, 'Elk in Fort Ouph')


def g305(s):
    """Desktop: mail 249 opens Unmatched Worst Abyss. Fort Ouph, with Piros: dungeon point 1, an
    NPC; item (10, 20), mail 76, back to Fort Ouph."""
    s.to_desktop()
    s.read_mail(249)
    s.until('mail 249 read', lambda: s.step_done(305, 0))
    s.log_in()
    to_town(s, FORT_OUPH)
    s.player_ready()
    s.invite(PIROS)
    s.gate((265, 58, 297))
    dungeon_points(s, (1,), 305, 'back to Fort Ouph')


def g306(s):
    """Desktop: mail 76. Lia Fail: Helba gives key item 12 and opens Cruel Vindictive Scars; the
    scene reloads the town. Cruel Vindictive Scars (protected): dungeon point 3 opens Graceful
    Tempting Fallen Angel and sends Kite back to Lia Fail."""
    s.to_desktop()
    s.read_mail(76)
    s.until('mail 76 read', lambda: s.step_done(306, 1))
    s.log_in()
    to_town(s, LIA_FAIL)
    s.play_scene(lambda: s.step_done(306, 4) and s.hook['playerReady'] == 1, 'Helba', timeout=600)
    s.gate((91, 100, 109))
    dungeon_points(s, (3,), 306, 'back to Lia Fail')


def g307(s):
    """Fort Ouph: Graceful Tempting Fallen Angel (protected). Dungeon point 1 leads to field 6: a
    boss, cutscenes 79/80/95; once it is gone, back to Fort Ouph, cutscenes 97/81."""
    s.to_desktop()
    s.log_in()
    to_town(s, FORT_OUPH)
    s.gate((96, 105, 114))
    s.enter_dungeon()
    s.leave_floor()  # point 1's boss scene ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(307, 4), 'the boss', timeout=600, point=1)
    s.play_scene(lambda: s.done(307), 'back to Fort Ouph', timeout=600)


def g308(s):
    """Lia Fail: Cruel Vindictive Scars again. Dungeon points 2, then 3, which leads to field 11: a
    boss, cutscene 82; once it is gone, cutscene 109 and back to Lia Fail."""
    s.to_desktop()
    s.log_in()
    to_town(s, LIA_FAIL)
    s.play_scene(lambda: s.step_done(308, 1) and s.hook['playerReady'] == 1, 'Lia Fail')
    s.gate((91, 100, 109))
    s.enter_dungeon()
    s.goto_point(2)
    s.play_scene(lambda: False, 'point 2')
    s.leave_floor()  # point 3's boss scene ends the dungeon
    s.goto_point(3)
    s.defeat(lambda: s.step_done(308, 8), 'the boss', timeout=600, point=3)
    s.play_scene(lambda: s.done(308), 'back to Lia Fail', timeout=600)


def g309(s):
    """Lia Fail: Helba and the others; the arrival scene runs on, reloads the town and completes
    the group."""
    s.to_desktop()
    s.log_in()
    to_town(s, LIA_FAIL)
    s.play_scene(lambda: s.done(309), 'Lia Fail', timeout=600)


def g310(s):
    """Lia Fail. With BlackRose, Cruel Vindictive Scars a third time. Dungeon point 4 leads to
    field 7: a boss, cutscene 99; once it is gone, cutscene 101 and back to Lia Fail, mails
    77/78/79."""
    s.to_desktop()
    s.log_in()
    to_town(s, LIA_FAIL)
    s.player_ready()
    s.invite(BLACKROSE)
    s.gate((91, 100, 109))
    s.enter_dungeon()
    s.leave_floor()  # point 4's boss scene ends the dungeon
    s.goto_point(4)
    s.defeat(lambda: s.step_done(310, 10), 'the boss', timeout=600, point=4)
    s.play_scene(lambda: s.done(310), 'back to Lia Fail', timeout=600)


# G311's four areas: words, whether it is built as a dungeon (events in dungeon 1), and the step
# whose flag marks its portal cleared
G311_AREAS = (
    ((92, 101, 110), True, 10),  # Splendid Emerald Nobleman
    ((93, 102, 111), False, 13),  # Dreaming Moonlit Gravestone
    ((94, 103, 112), False, 16),  # Muted Starving Dry Sea
    ((95, 104, 113), False, 19),  # Rotting Countless Sacrifice
)


def g311(s):
    """Desktop: mails 77 and 79. Top page: BBS 27/0-3 open four Ω areas. In each, dungeon point 1
    brings a magic portal; no scene sends Kite back, so he Gates Out after each one. The group
    completes once all four are cleared."""
    s.to_desktop()
    s.read_mail(77, 79)
    s.until('mails 77 and 79 read', lambda: s.step_done(311, 1) and s.step_done(311, 2))
    s.top_page()
    s.read_bbs((27, 0), (27, 1), (27, 2), (27, 3))
    s.until('the BBS steps', lambda: s.step_done(311, 7))
    for words, dungeon_built, step in G311_AREAS:
        s.log_in()
        to_town(s, LIA_FAIL)
        s.gate(words)
        if dungeon_built:
            s.leave_floor()
            s.take_stairs(up=False)
            s.floor = 0
        else:
            s.enter_dungeon()
            s.leave_floor()
        s.goto_point(1)
        s.defeat(lambda: s.step_done(311, step), f'the portal in {words}', point=1)
        s.player_ready()
        if s.done(311):
            break
        s.gate_out()


def g312(s):
    """Mac Anu: BlackRose. With her, Reincarnated Purgatorial Altar (protected): point 1, on B10, is
    the room whose door leads out of the dungeon to field 12: Cubia's last form, cutscenes 83/84,
    its floor glyphs and cores; once it is gone, Helba in field 11 (cutscene 86), then Lia Fail."""
    s.to_desktop()
    s.log_in()
    to_town(s, MAC_ANU)
    s.play_scene(lambda: s.step_done(312, 3) and s.hook['playerReady'] == 1, 'BlackRose')
    s.invite(BLACKROSE)
    s.gate((97, 106, 115))
    s.enter_dungeon()
    s.leave_floor()  # the boss's field ends the dungeon
    s.goto_point(1)
    s.defeat(lambda: s.step_done(312, 12), 'the boss', timeout=600, point=1)
    s.play_scene(lambda: s.done(312), 'Helba, then Lia Fail', timeout=900)


def g313(s):
    """Lia Fail. With BlackRose and Balmung, talk to BlackRose: "Are you ready?" Yes (the first
    choice). The town reloads with everyone, then field 8: the final boss, in two rounds; the game
    returns to the desktop, where the ending (G314) plays and asks to save the clear data. There is
    no next volume: the prompt closes and the desktop carries on."""
    s.to_desktop()
    s.log_in()
    to_town(s, LIA_FAIL)
    s.player_ready()
    s.invite(BLACKROSE, BALMUNG)  # step 10 needs BlackRose and someone else along
    s.talk(BLACKROSE)
    s.play_scene(lambda: s.step_done(313, 10), '"Are you ready?"')  # confirm taps choose Yes
    s.defeat(lambda: s.step_done(313, 21), 'the final boss', timeout=1200)
    s.until('back at the desktop', lambda: s.done(313), 900)
    # The desktop arrival plays the ending (group 314: cutscenes 89-93, Mac Anu, the Vol. 4 clear)
    s.until('the ending', lambda: s.done(314), 900)
    answer_final_prompt(s)


# Mac Anu's epilogue NPCs to talk to before Orca: four event NPCs (type 3), then BlackRose
EPILOGUE_NPCS = (135, 133, 131, 134)


def g315(s):
    """Desktop: only the mailer works until mail 81 is read; it opens Aqua Field. Mac Anu: talk to
    four NPCs and BlackRose, then Orca. With Orca, Aqua Field: dungeon point 3, back to Mac Anu."""
    s.to_desktop()
    s.read_mail(81)
    s.until('mail 81 read', lambda: s.step_done(315, 3))
    s.log_in()
    to_town(s, MAC_ANU)
    s.play_scene(lambda: s.step_done(315, 5) and s.hook['playerReady'] == 1, 'Mac Anu')
    for code in EPILOGUE_NPCS:
        s.talk(code, TARGET_NPC)
        s.play_scene(lambda: False, f'NPC {code}')
    s.talk(BLACKROSE)
    s.play_scene(lambda: s.step_done(315, 13), 'everyone talked to')
    s.talk(ORCA)
    s.play_scene(lambda: s.step_done(315, 17) and s.hook['playerReady'] == 1, 'Orca')
    s.invite(ORCA)
    s.gate((0, 13, 26))
    dungeon_points(s, (3,), 315, 'back to Mac Anu')


def g316(s):
    """Optional post-game reward: read mail 329."""
    s.to_desktop()
    s.read_mail(329)
    s.until('mail 329 read', lambda: s.done(316))


def g317(s):
    """Optional post-game reward: read mail 328."""
    s.to_desktop()
    s.read_mail(328)
    s.until('mail 328 read', lambda: s.done(317))


SCENARIOS = {300: g300, 301: g301, 302: g302, 303: g303, 304: g304, 305: g305, 306: g306, 307: g307, 308: g308,
             309: g309, 310: g310, 311: g311, 312: g312, 313: g313, 315: g315, 316: g316, 317: g317}
# Between Vol. 3's and Vol. 4's main events, and the Vol. 4 ending (314), which G313 plays through
NO_SCENARIO = tuple(range(220, 300)) + (314,)


def run(story, first, last, after_group=None):
    """All four volumes' scenarios, in group order (each volume's last group runs into the next
    volume's prompt group; Vol. 4's G313 answers the final prompt itself)."""
    scenarios = {**story_vol1.SCENARIOS, **story_vol2.SCENARIOS, **story_vol3.SCENARIOS, **SCENARIOS}
    no_scenario = (set(story_vol1.NO_SCENARIO) | set(story_vol2.NO_SCENARIO) | set(story_vol3.NO_SCENARIO)
                   | set(NO_SCENARIO))
    return story_vol1.run(story, first, last, scenarios, no_scenario, story_vol3.VOLUME_ENDS, after_group)
