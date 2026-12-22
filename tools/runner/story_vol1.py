"""Vol. 1 story scenarios for tools/pcsx2_test.py --test story.

One function per main event group (see docs/walkthrough_vol1.md and tools/evdecode.py). Each drives
the game with the test hook's story actions until its group's complete flag (event word bit 62) is
set; the runner checks that flag, so scenarios chain: --from 1 --to 31 plays the volume.

Scenarios run on the PINE side (Windows python) through the Story object the runner builds.
"""
import time

# Must match include/source/testhook.h
CMD = {
    'warp': 4, 'enter_world': 5, 'enter_dungeon': 6, 'goto_room': 7, 'check_floor': 8, 'log_out': 11,
    'data_drain': 15, 'goto_portal': 16, 'read_mail': 17, 'read_bbs': 18, 'operate': 19, 'talk_to': 20,
    'add_member': 21, 'chaos_gate': 22, 'event_point': 23, 'descend': 24, 'attack': 25, 'change_server': 26,
    'finish_tutorial_menu': 27, 'ascend': 28, 'goto_marker': 29, 'fill_gate_hack': 30, 'remove_member': 31, 'open_chest': 32, 'read_news': 33, 'goto_glyph': 34, 'open_gimmick': 35, 'make_room': 36, 'action_button': 37, 'goto_spot': 38, 'save': 1,
}
NOT_SAVE_POINT = -24  # Save's result in a field or dungeon
MENU_IDLE_IDS = (0xFFFFFFFF, 92)  # no menu, kMenuIdle (menuId reads unsigned)
QUIET_FRAMES = 60  # frames the player must be free before a group logs out
SCENE_OVER_FRAMES = 180  # frames free to act after which a scene is taken to be over
STREAM_SLACK = 900  # seconds added to every wait when cutscene streams play (--play-streams)
ROOM_STEP = 2  # goto_portal's result when it walked into the next room toward a portal
PORTAL_BUSY = 3  # goto_portal's result while a message or menu is up
ALL_PORTALS, SCENE_PORTALS = 1, 2  # goto_portal's arg (0: the area's own; a scene's portal waits for its story)
PORTALS_IN_EVENT_ROOMS = 8  # goto_portal flag: also walk into rooms that start an event
EVERY_CIRCLE = 16  # goto_portal flag: every magic circle not yet finished, loaded or not
MENU_DATA_DRAIN = 66  # kMenuDataDrain
MENU_ITEM_BOX = 32  # kMenuItemBox
MENU_GET_ITEM = 29  # kMenuGetItem: a pickup's window, or with 40 kinds held, "Exchange with a current item?"
MENU_REPLACE_ITEM = 30  # kMenuReplaceItem: the exchange's item list and confirmation
AREA_BAG_SLOTS = 30  # empty bag slots gate() leaves before an area (of 40): drops are picked up, not declined
MAKE_ROOM_EQUIPMENT = 0x10000  # make_room may throw away equipment no shop sells too (never a story's item)
MAKE_ROOM_ASK = 0x20000  # make_room only answers whether the open pickup window leaves its find
BAG_SLOTS_FOR_A_PICKUP = 4  # empty bag slots make_room leaves before a statue or a treasure box
CHEST_APPROACH = 2  # open_chest / open_gimmick's result after walking up to it
GIMMICK_ITEM_IDOL = 0x100000  # base->type of a dungeon's Gott Statue (the action button opens kMenuItemIdol)
MENU_GATE_HACK = 62  # kMenuGtHack
STRAY_MENUS = (21, 22, 24, 28)  # kMenuSpc, kMenuPc: talking to a party member; kMenuVender: a shop (G103's, whose keeper it has just talked to); kMenuGate: a gate object (G310's after-boss scene). Opened by a stray confirm tap
GATE_HACK_MENU = 2  # chaos_gate's result when the words open the gate hack menu
ATTACK_BUSY = 2  # attack's result while an enemy is there but Kite is still in his last attack
PORTAL_CLEAR_SECONDS = 600  # a big late-game field holds over a dozen portals
MAX_EROSION = 100  # the bracelet's erosion at which a drain can roll a forced game over
PORTAL_SPAWN_FRAMES = 150  # longest a portal takes from the player's arrival to its enemies appearing
COMPLETE = 1 << 62
# Bit 63: finished, pending. Scripts end with "set event flag -1"; the event manager turns every
# pending group complete (bit 62) at its next refresh (a scene change), which opens the next group.
FINISHED = 1 << 63
EVENT_FLAGS = 0x54F8  # ccSaveData::eventFlag
SCENE_TITLE, SCENE_DESKTOP, SCENE_TOPPAGE, SCENE_WORLD = 2, 3, 4, 6
TOPPAGE_MENU = 2
TOPPAGE_BACK = 2  # top page cursor rows: 0 log in, 1 BBS, 2 back
GATE_OUT_TO_TOPPAGE = 1  # log_out's arg for the personal menu's Gate Out
PAD_UP = 0x1000
PAD_DOWN = 0x4000

# Character IDs, target types and operations (docs/walkthrough_vol1.md)
KITE, MIA, ORCA, PIROS, ELK, BLACKROSE, MISTRAL = 0, 1, 2, 8, 10, 15, 16
TARGET_PC, TARGET_GATE = 2, 13
GATE = 16  # the Chaos Gate's target code
MAC_ANU, DUN_LOIREAG = 0, 1  # towns (servers)
LAST_TOWN = 0x8426  # ccSaveData::lastTown
TARGET_ITEM_SHOP = 8  # shop targets are types 8-12 (codes 0-4)
OP_TOPPAGE_LOGIN, OP_TOPPAGE_BBS, OP_GATE_OUT = 6, 7, 14


class StoryError(Exception):
    pass


class Story:
    """Story actions over the test hook. `ctx` gives the runner's hook, PINE reads and waits."""

    def __init__(self, ctx):
        self.hook = ctx['hook']
        self.drains = 0
        self.r32 = ctx['r32']
        self.w32 = ctx.get('w32')
        self.wait = ctx['wait']
        self.timeout = ctx['timeout']
        # With cutscene streams playing, any wait may span minutes of video
        self.slack = STREAM_SLACK if ctx.get('play_streams') else 0
        self.save_data = ctx['save_data']
        self.floor = 0
        # Debugging (--stop-after-gate): stop once a Chaos Gate transfer lands, to look around there
        self.stop_after_gate = ctx.get('stop_after_gate', False)
        self.gate_wait = ctx.get('gate_wait', 0)

    # -- state
    def word(self, group):
        base = self.r32(self.save_data) + EVENT_FLAGS + 8 * group
        return self.r32(base) | self.r32(base + 4) << 32

    def last_town(self):
        """The town (server) logging in lands in: ccSaveData::lastTown, a byte."""
        word = self.r32(self.r32(self.save_data) + (LAST_TOWN & ~3))
        return word >> 8 * (LAST_TOWN & 3) & 0xFF

    def return_to_town(self, town):
        """Make `town` the one logging in lands in again (after a sidequest elsewhere): log in, change
        server, and back to the desktop."""
        if self.last_town() == town:
            return
        self.to_desktop()
        self.log_in()
        self.player_ready()
        serial = self.hook['sceneSerial']
        if self.cmd('change_server', town) == 1:
            self.until(f'server {town}', lambda: self.hook['sceneSerial'] != serial and self.hook['scene'] == SCENE_WORLD)
        self.end_at_desktop()

    def done(self, group):
        return bool(self.word(group) & (COMPLETE | FINISHED))

    def save(self, group):
        """Save after a group, as a player would at the next save point (the runner keeps a copy of
        each, vol1_gNN.psu). The scene must be at the desktop, the top page or a town; a group that
        ends in a field or dungeon has no save of its own."""
        self.settle(30)
        result = self.cmd('save')
        if result == NOT_SAVE_POINT:
            print(f'  G{group}: ends away from a save point; no save')
            return
        if result != 1:
            raise StoryError(f'save after G{group} failed ({result})')
        print(f'SAVED {group}', flush=True)

    def play_scene(self, until, desc, timeout=300):
        """Play a scene through (OK through lines, tutorial menus) until `until()`, or until the player
        has been free to act for a while, meaning the scene is over without it. Returns until()."""
        quiet = [None]

        def over():
            if until():
                return True
            free = self.hook['playerReady'] == 1 and self.hook['menuId'] in MENU_IDLE_IDS
            if not free:
                quiet[0] = None
            elif quiet[0] is None:
                quiet[0] = self.hook['frames']
            return free and self.hook['frames'] - quiet[0] >= SCENE_OVER_FRAMES
        self.tutorial_menus(over, desc, timeout=timeout, confirm_when_locked=True)
        return until()

    def end_at_desktop(self):
        """Finish a group on the desktop: let any scene or dialog play out until the player has been
        free to act for a while, then log out and wait for the desktop. Saving mid-dialog and
        reloading The World would replay the scene from a half-finished state."""
        if self.hook['scene'] == SCENE_WORLD:
            quiet = [None]

            def settled():
                free = self.hook['playerReady'] == 1 and self.hook['menuId'] in MENU_IDLE_IDS
                if not free:
                    quiet[0] = None
                elif quiet[0] is None:
                    quiet[0] = self.hook['frames']
                return free and self.hook['frames'] - quiet[0] >= QUIET_FRAMES
            self.tutorial_menus(settled, 'the scene to finish', timeout=300, confirm_when_locked=True)
        if self.hook['scene'] != SCENE_DESKTOP:
            self.log_out()
        self.desktop_idle()

    def jump_to(self, group):
        """Mark every main group before `group` complete, as if a run had played them (testing one
        scenario from a new game). Area state the skipped groups would leave (party, items, gate
        marks) is not recreated."""
        base = self.r32(self.save_data) + EVENT_FLAGS
        for g in range(group):
            self.w32(base + 8 * g, 0)
            self.w32(base + 8 * g + 4, COMPLETE >> 32)

    def step_done(self, group, step):
        return bool(self.word(group) >> step & 1)

    def until(self, desc, cond, timeout=None):
        """Wait for cond, finishing any tutorial menu a scene opens meanwhile (as a player would)."""
        def check():
            self.check_alive()
            self.finish_tutorial_menu()
            return cond()
        if not self.wait(desc, check, (timeout or self.timeout) + self.slack, self.hook):
            raise StoryError(f'timed out: {desc} (menu {self.hook["menuId"]})')

    def check_alive(self):
        """A party wipe resets the save and returns to the title (scene 2), which the test boot then
        turns into a new game: stop at once instead of playing on in a fresh save. Story runs need
        the debug mode build (configure.py --debug-mode), where the party takes no damage."""
        if self.hook['scene'] == SCENE_TITLE:
            raise StoryError('game over: back at the title (is the build configured with --debug-mode?)')

    def finish_tutorial_menu(self):
        """Close an open tutorial menu (75-85), or back out of a party member's menu that a confirm
        tap opened (confirm is also the action button); returns whether one was closed."""
        menu = self.hook['menuId']
        if menu in STRAY_MENUS:
            self.hook['padTap'] = self.hook['padCancel']
            self.wait('', lambda: self.hook['padTap'] == 0, 10, self.hook)
            if self.wait('', lambda: self.hook['menuId'] != menu, 3, self.hook):
                print(f'  closed menu {menu}')
                return True
            return False
        if menu in (MENU_GET_ITEM, MENU_REPLACE_ITEM):  # open over a statue even while the player counts as ready
            # A pickup's window. With 40 kinds held it asks to exchange, taking only OK (GetItemMenu
            # case 21): Cancel, then OK, leaves a battle drop, as a player keeping their bag would
            # (statues and treasure boxes get room first: make_room). In the plain window Down does
            # nothing and OK closes it. Not tap(): until() calls back in here
            buttons = (PAD_DOWN, self.hook['padOk'])
            # (make_room's ask flag throws nothing away: whether the window will leave its find,
            # a bag with no slot for a new kind or 99 of it held already)
            declined = self.cmd('make_room', MAKE_ROOM_ASK) == 1
            if menu == MENU_REPLACE_ITEM:
                # (the port: the exchange's list itself, opened by a tap the question took. Cancel
                # there asks "Throw away <the find>?" with Yes first: Cancel, then OK leaves the drop.
                # Down, then OK answered No and went back to the list, round and round)
                buttons = (self.hook['padCancel'], self.hook['padOk'])
            for button in buttons:
                self.hook['padTap'] = button
                self.wait('', lambda: self.hook['padTap'] == 0, 10, self.hook)
                self.settle(8)
            if self.hook['menuId'] not in (MENU_GET_ITEM, MENU_REPLACE_ITEM):
                print('  left a drop: the bag is full' if declined else '  took a pickup')
            return True
        if menu not in TUTORIAL_MENUS or self.cmd('finish_tutorial_menu') != 1:
            return False
        if not self.wait('', lambda: self.hook['menuId'] != menu, 30, self.hook):
            raise StoryError(f'tutorial menu {menu} did not close')
        print(f'  tutorial menu {menu} finished')
        return True

    def settle(self, frames=30):
        start = self.hook['frames']
        self.wait('', lambda: self.hook['frames'] > start + frames, 30, self.hook)

    # -- commands
    def cmd(self, name, arg=0, need=None):
        seq = self.hook['seq']
        self.hook['arg'] = arg
        self.hook['command'] = CMD[name]
        if not self.wait('', lambda: self.hook['seq'] != seq, 30, self.hook):
            raise StoryError(f'{name}({arg}): no response')
        result = self.hook['result']
        if result > 0x7FFFFFFF:
            result -= 1 << 32
        if need is not None and result != need:
            raise StoryError(f'{name}({arg:#x}) returned {result}, expected {need}')
        return result

    def scene_change(self, desc, name, arg=0, ready=lambda h: h['playerReady'] == 1):
        serial = self.hook['sceneSerial']
        self.cmd(name, arg, need=1)
        self.until(desc, lambda: self.hook['sceneSerial'] != serial and ready(self.hook))

    def player_ready(self):
        self.until('player can act', lambda: self.hook['playerReady'] == 1)

    def desktop_idle(self):
        self.until('desktop idle', lambda: self.hook['scene'] == SCENE_DESKTOP and self.hook['desktopIdle'] == 1)

    # -- story actions
    def read_mail(self, *mails):
        self.desktop_idle()
        for m in mails:
            self.until(f'mail {m} delivered', lambda: self.cmd('read_mail', m) == 1, 60)

    def read_news(self, *items):
        self.desktop_idle()
        for n in items:
            self.until(f'news {n} delivered', lambda: self.cmd('read_news', n) == 1, 60)

    def read_bbs(self, *posts):
        for thread, post in posts:
            self.until(f'BBS {thread}/{post} posted', lambda: self.cmd('read_bbs', thread << 16 | post) == 1, 60)

    def top_page(self):
        """Desktop: launch The World and wait for the top page menu."""
        self.desktop_idle()
        self.hook['desktopLaunch'] = 1
        self.until('top page', lambda: self.hook['scene'] == SCENE_TOPPAGE and self.hook['toppageMode'] == TOPPAGE_MENU)

    def gate_out(self):
        """The World: Gate Out to the top page (story scenes may wait there)."""
        self.player_ready()
        self.cmd('log_out', GATE_OUT_TO_TOPPAGE, need=1)
        self.until('top page', lambda: self.hook['scene'] == SCENE_TOPPAGE and self.hook['toppageMode'] == TOPPAGE_MENU)

    def top_page_back(self):
        """Top page: choose "back" (operation 8) and wait for the desktop."""
        while self.hook['toppageCursor'] != TOPPAGE_BACK:
            self.tap(PAD_UP)
            self.settle(8)
        serial = self.hook['sceneSerial']
        self.tap(self.hook['padOk'])
        self.until('desktop', lambda: self.hook['sceneSerial'] != serial and self.hook['scene'] == SCENE_DESKTOP)

    def log_in(self):
        """Desktop or top page: log in to The World at the last town (story scenes may start at once)."""
        # (2: a server that keeps characters is sending its copy of Kite: ask again, as the top page
        # waits for it)
        serial = self.hook['sceneSerial']
        deadline = time.time() + 30
        result = self.cmd('enter_world')
        while result == 2 and time.time() < deadline:
            time.sleep(0.2)
            result = self.cmd('enter_world')
        if result != 1:
            raise StoryError(f'enter_world returned {result}, expected 1')
        self.until('town', lambda: self.hook['sceneSerial'] != serial and self.hook['scene'] == SCENE_WORLD)

    def tap(self, buttons):
        """Press buttons for exactly one frame (the game clears padTap), then let a frame release them."""
        self.hook['padTap'] = buttons
        self.until('', lambda: self.hook['padTap'] == 0, 10)
        self.settle(2)

    def tutorial_menus(self, done, desc, timeout=120, confirm_when_locked=False):
        """Story scenes open tutorial menus and wait for the player; finish each as a player would.
        With confirm_when_locked, also press OK while the player cannot act (scripted fights wait for
        attacks on a held target; prompts wait for OK)."""
        end = time.time() + timeout + self.slack
        while not done():
            if time.time() > end:
                raise StoryError(f'timed out: {desc} (menu {self.hook["menuId"]})')
            self.check_alive()
            if self.finish_tutorial_menu():
                continue
            if confirm_when_locked and self.hook['playerReady'] != 1:
                self.tap(self.hook['padOk'])
                continue
            time.sleep(0.1)

    def log_out(self):
        serial = self.hook['sceneSerial']
        self.cmd('log_out', need=1)
        self.until('desktop', lambda: self.hook['sceneSerial'] != serial)
        self.desktop_idle()

    def log_out_any(self):
        """Log out without waiting for an idle desktop (desktop story scenes may start at once)."""
        serial = self.hook['sceneSerial']
        self.cmd('log_out', need=1)
        self.until('desktop', lambda: self.hook['sceneSerial'] != serial and self.hook['scene'] == SCENE_DESKTOP)

    def to_desktop(self):
        """From The World or the top page, log out to the desktop (a no-op there already)."""
        if self.hook['scene'] != SCENE_DESKTOP:
            if self.hook['scene'] == SCENE_WORLD:
                # as a player does it: the menu's Gate Out, then the top page's way back (the hook's
                # log_out goes straight to the desktop, past what the top page does)
                self.gate_out()
                self.top_page_back()
            else:
                self.log_out()
        self.desktop_idle()

    def goto_marker(self, num):
        """Walk onto event marker num (scenes that start when Kite comes near a spot)."""
        self.player_ready()
        self.cmd('goto_marker', num, need=1)

    def change_server(self, town):
        """Chaos Gate "Other Servers": go to town's server."""
        self.player_ready()
        serial = self.hook['sceneSerial']
        self.cmd('change_server', town, need=1)
        self.until(f'server {town}', lambda: self.hook['sceneSerial'] != serial and self.hook['scene'] == SCENE_WORLD)

    def open_chest(self):
        """Open the nearest treasure box in this room (the action button's item box menu) and wait for
        the menu to close."""
        self.player_ready()
        self.make_room()
        self.until('a treasure box', lambda: self.cmd('open_chest') == 1, 30)  # 2: walked up to it first
        self.wait('', lambda: self.hook['menuId'] == MENU_ITEM_BOX, 10, self.hook)
        self.tutorial_menus(lambda: self.hook['menuId'] != MENU_ITEM_BOX and self.hook['playerReady'] == 1,
                            'the treasure box', confirm_when_locked=True)

    def make_room(self):
        """Before a statue or a treasure box: throw bag items away (consumables first) so what it holds
        fits, as a player with 40 kinds would in the item menu."""
        self.cmd('make_room', BAG_SLOTS_FOR_A_PICKUP)

    def open_statue(self):
        """Take the items from the room's Gott Statue (an item idol: the action button opens its menu,
        one window per item, OK through each)."""
        self.player_ready()
        self.make_room()
        self.until('a statue', lambda: self.cmd('open_gimmick', GIMMICK_ITEM_IDOL) == 1, 30)  # 2: walked up first
        self.statue_menu()

    def statue_menu(self):
        """The statue's menu has been asked for: OK through its item windows until it closes."""
        self.wait('', lambda: self.hook['menuId'] not in MENU_IDLE_IDS, 10, self.hook)
        self.tutorial_menus(lambda: self.hook['menuId'] in MENU_IDLE_IDS and self.hook['playerReady'] == 1,
                            'the statue', confirm_when_locked=True)

    def take_statue(self):
        """Empty this room's Gott Statue if it has one (an untaken item counts as an active object);
        returns whether there was one."""
        self.make_room()
        statue = self.cmd('open_gimmick', GIMMICK_ITEM_IDOL)
        if statue == 1:
            self.statue_menu()  # the check itself opened it
        elif statue == CHEST_APPROACH:
            self.open_statue()
        return statue in (1, CHEST_APPROACH)

    def finish_at_point(self, point, done, desc, timeout=600):
        """At a dungeon event point whose step waits for "no active objects": play its scene until
        done(); if it does not come, take the room's statue item (an untaken one counts as active),
        then clear the floor (its portals count too) and step back onto the point."""
        if self.play_scene(done, desc, timeout=timeout):
            return True
        if self.take_statue() and self.play_scene(done, desc, timeout=timeout):
            return True
        self.leave_floor()
        self.goto_point(point)
        return self.play_scene(done, desc, timeout=timeout)

    def hack_gate(self, words):
        """A protected area: the words open the gate hack menu; fill the gauge with the cores it needs
        (as the D-pad does), Execute, and OK through any lines until the party transfers."""
        self.player_ready()
        serial = self.hook['sceneSerial']
        code = words[0] | words[1] << 10 | words[2] << 20
        result = self.cmd('chaos_gate', code)
        # (refused, tried again for a while, as gate(): on a server running the story the step
        # that allows the words comes a round trip after a member joins: G24's 0x15 on 0x17)
        deadline = time.time() + 10
        while result == 0 and time.time() < deadline:
            time.sleep(0.5)
            self.player_ready()
            result = self.cmd('chaos_gate', code)
        if result != GATE_HACK_MENU:
            raise StoryError(f'chaos_gate({code:#x}) returned {result}, expected {GATE_HACK_MENU}')
        self.finish_gate_hack(serial)

    def finish_gate_hack(self, serial):
        """The gate hack menu is open: fill the gauge, Execute, OK through lines until the transfer."""
        self.until('the gate hack menu', lambda: self.cmd('fill_gate_hack') == 1, 60)
        end = time.time() + 300 + self.slack
        while self.hook['sceneSerial'] == serial:
            if time.time() > end:
                raise StoryError(f'timed out: the gate hack (menu {self.hook["menuId"]})')
            self.tap(self.hook['padOk'])
            time.sleep(0.3)
        self.player_ready()
        self.floor = 0

    def invite(self, *members):
        """Member Address invites, one at a time (each join loads its member; the hook reports busy
        until it has), then wait for the last join to finish."""
        for member in members:
            self.player_ready()
            self.until(f'invite {member}', lambda: self.cmd('add_member', member) == 1, 60)  # busy: retried
        self.until('the party joined', lambda: self.cmd('add_member', members[-1]) != PORTAL_BUSY, 60)
        self.player_ready()

    def talk(self, code, type_=TARGET_PC):
        self.player_ready()
        self.until(f'talk to {code}', lambda: self.cmd('talk_to', type_ << 16 | code) == 1, 30)

    def gate(self, words, clear_bag=True):
        """Chaos Gate words: the party transfers, or for a protected area the gate hack menu opens
        and is filled and confirmed (hack_gate). First the bag is cleared to AREA_BAG_SLOTS empty
        slots, as a player tidies up before a long area: with a full bag every battle drop asks to
        exchange, and declining takes several windows (clear_bag=False keeps what was just bought)."""
        w0, w1, w2 = words
        self.player_ready()
        if self.gate_wait:
            print(f'  waiting {self.gate_wait:.0f} s for the party', flush=True)
            time.sleep(self.gate_wait)
            self.player_ready()
        if clear_bag:
            # (with equipment: by Vol. 4 a bag of unsold equipment drops left 2 slots of 30, and
            # most drops were left)
            self.cmd('make_room', AREA_BAG_SLOTS | MAKE_ROOM_EQUIPMENT)
        serial = self.hook['sceneSerial']
        result = self.cmd('chaos_gate', w0 | w1 << 10 | w2 << 20)
        # Refused, tried again for a while: on a server running the story, the step that allows
        # the area (often a member just invited: 0x14 on 0x18) comes a round trip after the change
        deadline = time.time() + 10
        while result == 0 and time.time() < deadline:
            time.sleep(0.5)
            self.player_ready()
            result = self.cmd('chaos_gate', w0 | w1 << 10 | w2 << 20)
        if result == GATE_HACK_MENU:
            self.finish_gate_hack(serial)
        elif result == 1:
            self.until(f'gate {words}', lambda: self.hook['sceneSerial'] != serial and self.hook['playerReady'] == 1)
        else:
            raise StoryError(f'gate {words} refused ({result})')
        self.floor = 0
        if self.stop_after_gate:
            raise StoryError(f'stopped after the gate {words} (--stop-after-gate)')

    def enter_dungeon(self, timeout=180):
        """Enter the field's dungeon. Story scenes in the field may open tutorial menus first, and a
        request made while one is up is dropped, so finish them and ask again until the scene changes."""
        self.player_ready()
        self.clear_enemies(desc='field portals', timeout=PORTAL_CLEAR_SECONDS)
        serial = self.hook['sceneSerial']
        end = time.time() + timeout + self.slack
        while self.hook['sceneSerial'] == serial:
            if time.time() > end:
                raise StoryError(f'timed out: dungeon (menu {self.hook["menuId"]})')
            if self.finish_tutorial_menu():
                continue
            if self.hook['playerReady'] == 1:
                self.cmd('enter_dungeon')
                self.settle(60)
                continue
            time.sleep(0.1)
        self.player_ready()
        self.floor = 0

    def take_stairs(self, up):
        """Walk room by room to this floor's stair room and take the stairs (the game's own floor
        change)."""
        name = 'ascend' if up else 'descend'
        while True:
            self.player_ready()
            serial = self.hook['sceneSerial']
            result = self.cmd(name)
            if result not in (1, ROOM_STEP):
                raise StoryError(f'{name} refused ({result})')
            self.until(f'{name} scene', lambda: self.hook['sceneSerial'] != serial and self.hook['playerReady'] == 1)
            if result == 1:
                print(f'  floor B{self.floor + (0 if up else 2)}')
                return

    def goto_point(self, num):
        """Walk to dungeon event point num: down the stairs to its floor, then into its room."""
        self.player_ready()
        where = self.cmd('event_point', num)
        if where < 0:
            raise StoryError(f'no event point {num} in this dungeon')
        floor, room = where >> 16, where & 0xFFFF
        start = time.time()
        self.goto_room(room, floor)
        print(f'  event point {num} (B{floor + 1} room {room}): {time.time() - start:.1f}s')

    def goto_room(self, room, floor=None):
        """Walk to dungeon room `room` on `floor` (this one by default): portals cleared, the stairs to
        its floor, then room by room through the doors. Stops early where a door leads out of the
        dungeon (Skeith's arena, Mirror World's B3 room 3)."""
        while floor is not None and self.floor != floor:
            self.leave_floor()
            up = self.floor > floor
            self.take_stairs(up)
            self.floor += -1 if up else 1
        steps = 0
        refused_until = None
        while True:  # room by room through the doors; 1 once in the room
            if not steps:
                self.player_ready()
            serial = self.hook['sceneSerial']
            result = self.cmd('goto_room', room)
            if result == 1:
                return
            if result != ROOM_STEP:
                if steps:  # the last door led out of the dungeon
                    return
                # (the port: just after a floor change, at a high frame rate, the hook can find the
                # player not yet free or the floor not yet its own; a refusal stands after a while)
                refused_until = refused_until or time.time() + 10 + self.slack
                if time.time() < refused_until:
                    time.sleep(0.25)
                    continue
                raise StoryError(f'goto_room({room}) refused ({result})')
            steps += 1
            # A room's scene may end the dungeon (a change to the desktop) instead of handing back control
            self.until(f'door toward room {room}', lambda: self.hook['sceneSerial'] != serial and
                       (self.hook['playerReady'] == 1 or self.hook['scene'] != SCENE_WORLD))
            if self.hook['scene'] != SCENE_WORLD:
                return

    def defeat(self, until, desc, timeout=300, point=None):
        """Boss and Data Bug fights: attack the nearest enemy, Data Drain one that outlasts a few
        swings (a Data Bug cannot be beaten otherwise), step onto a lit floor glyph (Cubia's last
        form), and with no enemy in sight open the magic portal a scene brings it in, until
        `until()`."""
        end = time.time() + timeout + self.slack
        drains = attacks = glyphs = 0
        while not until():
            if time.time() > end:
                raise StoryError(f'timed out: {desc} ({drains} drains, {attacks} attacks)')
            self.check_alive()
            if self.finish_tutorial_menu() or self.hook['playerReady'] != 1:
                time.sleep(0.1)
                continue
            # The hook drains only an enemy that has outlasted a few swings (a Data Bug, or a boss
            # whose story needs the drain): the debug build kills a normal one with the first
            if self.drain(until):
                drains += 1
            elif self.cmd('attack') in (1, ATTACK_BUSY):
                attacks += 1
                time.sleep(0.25)
            elif self.cmd('goto_glyph') == 1:
                # Cubia's last form: a lit floor glyph calls its next core once Kite stands on it
                glyphs += 1
                self.settle(60)
            else:
                # Scenes often bring the enemy in a magic portal, which opens when Kite comes near
                serial = self.hook['sceneSerial']
                portal = self.cmd('goto_portal', SCENE_PORTALS)
                if portal == PORTAL_BUSY:
                    time.sleep(0.2)
                elif portal == ROOM_STEP:
                    self.until('door toward the scene portal', lambda: self.hook['sceneSerial'] != serial and self.hook['playerReady'] == 1)
                    self.wait_for_enemy()
                elif portal:
                    self.wait_for_enemy()
                elif point is not None and not until():
                    # Chasing an enemy can carry Kite through a door; the scene's condition is checked in
                    # the event point's room (the scene may also have ended the dungeon meanwhile)
                    try:
                        self.goto_point(point)
                    except StoryError:
                        pass
                    self.settle(60)
                else:
                    self.settle(8)
        print(f'  {desc}: {drains} drains, {attacks} attacks' + (f', {glyphs} glyphs' if glyphs else ''))

    def drain(self, until=lambda: False):
        """Data Drain the enemy the last attacks were held on once it has outlasted a few swings, as a
        player does to beat a Data Bug (attacks cannot). Returns whether a drain started. Each drain
        raises the bracelet's erosion; at its maximum a drain can end the game (a forced game over
        that wipes the save), so the runner refuses then: normal kills bring it back down."""
        if self.hook['erosion'] >= MAX_EROSION:
            raise StoryError(f'erosion at {self.hook["erosion"]}: a drain now could end the game')
        if self.cmd('data_drain') != 1:
            return False
        # The drain menu opens on the menu thread's next frame; act again only once it closed
        if not self.wait('drain menu open', lambda: self.hook['menuId'] == MENU_DATA_DRAIN, 10, self.hook):
            raise StoryError('Data Drain menu did not open')
        self.until('drain finished', lambda: self.hook['menuId'] != MENU_DATA_DRAIN and (self.hook['playerReady'] == 1 or until()), 120)
        self.drains += 1
        self.settle(30)
        return True

    def wait_for_enemy(self):
        """A portal opens about 50 frames after the player arrives, then its enemies appear: wait for
        one to attack before moving on (an item portal brings none). Returns whether one attacked."""
        start = self.hook['frames']
        while self.hook['frames'] < start + PORTAL_SPAWN_FRAMES:
            if self.hook['playerReady'] == 1 and self.cmd('attack') in (1, ATTACK_BUSY):
                return True
            time.sleep(0.1)
        return False

    def leave_floor(self):
        """Before leaving a dungeon floor (stairs, or a scene that ends the dungeon): open every magic
        portal on it and defeat what comes out."""
        self.player_ready()
        self.clear_enemies(desc=f'B{self.floor + 1} portals', timeout=PORTAL_CLEAR_SECONDS)

    def clear_enemies(self, ready=lambda: True, desc='enemies cleared', timeout=180, scene=False, event_rooms=False):
        # event_rooms: a quest that needs every portal: into event rooms too, and every unfinished circle
        """Fight until no enemy or active magic portal is left (once `ready()`): attack the nearest
        enemy, draining one that outlasts a few swings; with none, open the next portal (in a
        dungeon, walking room to room through the doors, rooms that start an event last)."""
        end = time.time() + timeout + self.slack
        portals = attacks = 0
        while True:
            if time.time() > end:
                raise StoryError(f'timed out: {desc} ({portals} portals, {attacks} attacks so far; menu {self.hook["menuId"]}, '
                                 f'player ready {self.hook["playerReady"]})')
            self.check_alive()
            if self.finish_tutorial_menu() or self.hook['playerReady'] != 1:
                time.sleep(0.1)
                continue
            if self.drain():  # only an enemy that outlasted a few swings: a portal's Data Bug
                continue
            if self.cmd('attack') in (1, ATTACK_BUSY):
                attacks += 1
                time.sleep(0.25)
                continue
            serial = self.hook['sceneSerial']
            portal = self.cmd('goto_portal', (ALL_PORTALS if scene else 0) | ((PORTALS_IN_EVENT_ROOMS | EVERY_CIRCLE) if event_rooms else 0))
            if portal == PORTAL_BUSY:
                time.sleep(0.2)
            elif portal == ROOM_STEP:
                self.until('door toward a portal', lambda: self.hook['sceneSerial'] != serial and self.hook['playerReady'] == 1)
                # Rooms are small: arriving can bring Kite within a portal's opening range
                if self.wait_for_enemy():
                    attacks += 1
            elif portal:
                portals += 1
                if self.wait_for_enemy():
                    attacks += 1
            elif ready():
                print(f'  {desc}: {portals} portal visits, {attacks} attacks')
                return


# -- scenarios: one per main event group ---------------------------------------------------------

def g1(s):
    """Opening (desktop): read Orca's and the operator's first mails."""
    s.read_mail(4, 5)


# Tutorial menus scenes open and wait on (MenuId in include/source/menu.h)
# 75 personal, 76 party, 77 invite, 78 Chaos Gate, 79 gate words, 80 personal (skills), 81 skill,
# 82 target, 83 chat, 84/85 item box
TUTORIAL_MENUS = tuple(range(75, 86))


def g2(s):
    """Log in to Mac Anu: Orca gives his address, Kite invites him (the party tutorial menu), and
    Orca takes him to Aqua Field (the Chaos Gate tutorial menu)."""
    s.log_in()
    s.tutorial_menus(lambda: s.done(2), 'Orca\'s party and gate tutorial')


def g3(s):
    """Aqua Field with Orca: the camera, map, battle (a held portal enemy), skill and chat tutorials
    run on arrival. The group sets no finished flag of its own; G4's ending completes it."""
    s.tutorial_menus(lambda: s.step_done(3, 5), 'Orca\'s field tutorials', timeout=300, confirm_when_locked=True)
    s.player_ready()


def g4(s):
    """Aqua Field's dungeon: the tutorial rooms, the trap room's portal, the statue; Orca is drained."""
    s.enter_dungeon()
    for point in (1, 6, 4, 2):
        s.goto_point(point)
        s.settle()
    s.clear_enemies(lambda: s.step_done(4, 6), 'trap room cleared', scene=True)  # the trap's portal
    s.goto_point(5)
    s.settle()
    s.leave_floor()  # point 3's scene ends the dungeon
    s.goto_point(3)
    s.until('tutorial over, back at the desktop', lambda: s.done(4), 300)


def g10(s):
    """Kite's friend is hospitalized (desktop): read mail 6; on the top page read BBS thread 2 post 0;
    back at the desktop read the unreadable mail 7; one more top page visit completes the group."""
    s.read_mail(6)
    s.top_page()
    s.read_bbs((2, 0))
    s.log_out()
    s.read_mail(7)
    s.top_page()


def g11(s):
    """Mac Anu: at the Chaos Gate BlackRose asks for help ("Yes, by all means", the first choice). Invite her, gate to
    Hidden Forbidden Holy Ground and enter the church (the field's block 1): the book scene gives
    Kite the bracelet and returns to Mac Anu."""
    s.log_in()
    s.tutorial_menus(lambda: s.hook['playerReady'] == 1, 'arrival scene', confirm_when_locked=True)
    s.talk(GATE, TARGET_GATE)  # she only brushes Kite off when talked to; she calls out at the gate
    s.tutorial_menus(lambda: s.step_done(11, 7), 'BlackRose\'s request', confirm_when_locked=True)
    s.player_ready()
    s.invite(BLACKROSE)
    s.gate((1, 14, 27))
    s.talk(BLACKROSE)
    s.tutorial_menus(lambda: s.hook['playerReady'] == 1, 'BlackRose at the church', confirm_when_locked=True)
    s.enter_dungeon()
    s.tutorial_menus(lambda: s.done(11), 'the book and the bracelet', timeout=600, confirm_when_locked=True)


def g12(s):
    """Back home (desktop): read mails 8 and 9, then BBS thread 2 post 1 on the top page."""
    s.to_desktop()
    s.read_mail(8, 9)
    s.top_page()
    s.read_bbs((2, 1))


def g13(s):
    """Mac Anu: walking into the alley (marker 31) starts the scene with Mia and Elk (cutscene 13)."""
    s.log_in()
    s.goto_marker(31)
    s.tutorial_menus(lambda: s.done(13), 'the alley scene', timeout=300, confirm_when_locked=True)


def g14(s):
    """Top page: BBS 3/0 and 5/0 give Sea of Sand and Twin Hills. Expansive Haunted Sea of Sand's
    dungeon: the administrator's notice (point 1), then the first Data Bug (point 2), drained with
    Mistral's help; the game returns to Mac Anu."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((3, 0), (5, 0))
    s.log_in()
    s.gate((2, 15, 28))
    s.enter_dungeon()
    s.goto_point(1)
    s.settle()
    s.goto_point(2)
    s.defeat(lambda: s.step_done(14, 10), 'the Data Bug', point=2)
    s.until('back in Mac Anu', lambda: s.done(14), 300)


def g15(s):
    """Mac Anu: Piros asks for help and gives Indiscreet Gluttonous Pilgrimage. In its dungeon, point 2,
    then point 1: a Data Bug, drained with Piros; the game returns to Mac Anu."""
    s.log_in()
    s.tutorial_menus(lambda: s.step_done(15, 2), 'Piros\'s request', confirm_when_locked=True)
    s.gate((117, 133, 156))
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.defeat(lambda: s.step_done(15, 8), 'the Data Bug', point=1)
    s.until('back in Mac Anu', lambda: s.done(15), 300)


def g16(s):
    """Desktop: mails 10 and 11. Mac Anu: using a shop (the item shop here) gives the Book of Law."""
    s.to_desktop()
    s.read_mail(10, 11)
    s.until('mail 11 read', lambda: s.step_done(16, 4))
    s.log_in()
    s.talk(0, TARGET_ITEM_SHOP)
    s.tutorial_menus(lambda: s.done(16), 'the Book of Law', confirm_when_locked=True)


def g17(s):
    """Desktop: mail 12 gives Boundless Corrupted Fort Walls, entered alone. Dungeon point 1, then
    point 4: near marker 1 a Data Bug appears; once drained, Mia and Elk arrive and the game returns
    to Mac Anu."""
    s.to_desktop()
    s.read_mail(12)
    s.log_in()
    s.gate((3, 16, 29))
    s.enter_dungeon()
    s.goto_point(1)
    s.settle()
    s.goto_point(4)
    s.goto_marker(1)
    s.defeat(lambda: s.step_done(17, 15), 'the Data Bug', point=4)
    s.until('back in Mac Anu', lambda: s.done(17), 300)


def g18(s):
    """Mac Anu: Mia and Elk give their addresses; with both in the party, the Chaos Gate starts Mia's
    gate hacking lesson. Closed Oblivious Twin Hills' words open the gate hack menu, which takes the
    party there once confirmed. Dungeon points 2, then 1: a Data Bug. Back in Mac Anu, the
    top page's BBS thread 5 posts 1 and 2 complete the group."""
    words = (4, 17, 30)
    s.log_in()
    s.tutorial_menus(lambda: s.hook['playerReady'] == 1, 'Mia and Elk', confirm_when_locked=True)
    s.invite(MIA, ELK)
    s.talk(GATE, TARGET_GATE)
    s.tutorial_menus(lambda: s.step_done(18, 7), 'Mia\'s lesson', confirm_when_locked=True)
    s.player_ready()
    s.hack_gate(words)  # Mia explains the gauge while the menu is up
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.defeat(lambda: s.step_done(18, 20), 'the Data Bug', point=1)
    s.until('back in Mac Anu', lambda: s.hook['scene'] == SCENE_WORLD and s.hook['playerReady'] == 1, 300)
    s.to_desktop()
    s.top_page()
    s.read_bbs((5, 1), (5, 2))


def g19(s):
    """Mac Anu: arriving plays cutscene 16 and gives key item 14."""
    s.log_in()
    s.tutorial_menus(lambda: s.done(19), 'the arrival scene', confirm_when_locked=True)


def g20(s):
    """Top page: BBS 3/1, 4/2 and 6/0; desktop: mails 13 and 14 open the Theta server. From Mac Anu
    to Dun Loireag, where BlackRose waits and joins. Quiet Eternal White Devil's dungeon, points 2
    and 1: nobody is there, and the game returns to Dun Loireag."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((3, 1), (4, 2), (6, 0))
    s.log_out()
    s.read_mail(13, 14)
    s.until('the Theta server opened', lambda: s.step_done(20, 5))  # the desktop reacts to both mails
    s.log_in()
    s.tutorial_menus(lambda: s.step_done(20, 6) and s.hook['playerReady'] == 1, 'Mac Anu', confirm_when_locked=True)
    s.change_server(DUN_LOIREAG)
    s.tutorial_menus(lambda: s.step_done(20, 8) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.gate((5, 18, 31))
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.tutorial_menus(lambda: s.done(20), 'nobody there', timeout=300, confirm_when_locked=True)


def g21(s):
    """Back to Mac Anu: Mia and Elk, then Elk asks for help. Party: Kite and Elk only. Plenteous
    Smiling Hypha's dungeon, points 1 and 2: Mia, and a portal (code 235) to clear; the game returns
    to Mac Anu."""
    s.log_in()  # at Dun Loireag, where G20 ended
    s.change_server(MAC_ANU)
    s.tutorial_menus(lambda: s.step_done(21, 4) and s.hook['playerReady'] == 1, 'Mia and Elk', confirm_when_locked=True)
    s.cmd('remove_member', BLACKROSE)  # the party must be Kite and Elk alone
    s.talk(ELK)
    s.tutorial_menus(lambda: s.hook['playerReady'] == 1, 'Elk\'s request', confirm_when_locked=True)
    s.invite(ELK)
    s.gate((6, 19, 32))
    s.enter_dungeon()
    s.goto_point(1)
    s.settle()
    s.goto_point(2)
    s.defeat(lambda: s.step_done(21, 15), 'the portal', point=2)
    s.until('back in Mac Anu', lambda: s.done(21), 300)


def g22(s):
    """Top page visit, then Mac Anu: Mia gives Piros the potion, and he needs a cure. Party: Piros.
    Putrid Hot-blooded Scaffold's dungeon: a remedy chest at each of points 1-4 (B1-B4); Piros takes
    each remedy as Kite picks it up, and recovers once he has all four. Then out to the desktop."""
    s.to_desktop()
    s.top_page()
    s.until('the top page step', lambda: s.step_done(22, 1))
    s.log_in()
    s.tutorial_menus(lambda: s.step_done(22, 4) and s.hook['playerReady'] == 1, 'the potion', confirm_when_locked=True)
    s.invite(PIROS)
    s.gate((118, 134, 157))
    s.enter_dungeon()
    for point in range(1, 5):
        s.goto_point(point)
        # The remedy's room may hold other boxes: open them until Piros has the remedy
        while not s.step_done(22, 20 + point):
            s.open_chest()
            s.settle(30)
            # (the port: Piros takes the remedy a moment after the pickup; at a high frame rate the
            # step can land after settle, and with no box left the next open_chest timed out)
            s.wait('', lambda: s.step_done(22, 20 + point), 10, s.hook)
            s.player_ready()
    if not s.play_scene(lambda: s.done(22), 'Piros recovers'):  # it usually plays as the last remedy is taken
        s.goto_point(5)
    s.tutorial_menus(lambda: s.done(22), 'Piros recovers', timeout=300, confirm_when_locked=True)
    s.player_ready()
    s.log_out()  # out of the dungeon (Sprite Ocarina, Gate Out, log out): G23 starts at the top page


def g23(s):
    """Top page: BBS 4/3-5 and 7/0 bring mail 15, which gives Cursed Despaired Paradise. Dun
    Loireag: BlackRose joins. The area is protected and Kite lacks the virus cores: the words open
    the gate hack menu, which he cancels (a player would hold too few cores to fill it; the debug
    build's refill would let the hack through). Mail 16 follows."""
    words = (8, 21, 34)
    s.to_desktop()
    s.top_page()
    s.read_bbs((4, 3), (4, 4), (4, 5), (7, 0))
    s.log_out()
    s.read_mail(15)
    s.until('Paradise\'s keywords', lambda: s.step_done(23, 2))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(23, 5) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.settle()  # let the event update the gate restrictions
    s.cmd('chaos_gate', words[0] | words[1] << 10 | words[2] << 20, need=GATE_HACK_MENU)
    end = time.time() + 300 + s.slack
    while not s.done(23):  # cancel the hack menu; OK only for the message boxes around it
        if time.time() > end:
            raise StoryError(f'timed out: not enough virus cores (menu {s.hook["menuId"]})')
        if s.hook['menuId'] == MENU_GATE_HACK:
            s.tap(s.hook['padCancel'])
        elif s.hook['playerReady'] != 1:
            s.tap(s.hook['padOk'])
        time.sleep(0.3)


def g24(s):
    """Desktop: mail 16. Dun Loireag: Mistral gives key item 61 and Collapsed Momentary Spiral's
    keywords; it is protected, so its words open the gate hack menu. Party: Mistral. Dungeon point 1, then point 2: a portal (code
    224) whose Data Bug is drained; the game returns to Dun Loireag."""
    s.to_desktop()
    s.read_mail(16)
    s.until('mail 16 read', lambda: s.step_done(24, 3))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(24, 6) and s.hook['playerReady'] == 1, 'Mistral', confirm_when_locked=True)
    s.invite(MISTRAL)
    s.hack_gate((7, 20, 33))
    s.enter_dungeon()
    s.goto_point(1)
    s.settle()
    s.goto_point(2)
    s.defeat(lambda: s.step_done(24, 13), 'the Data Bug', point=2)
    s.until('back in Dun Loireag', lambda: s.done(24), 300)


def g25(s):
    """Desktop: mail 17. Dun Loireag: BlackRose joins. Cursed Despaired Paradise is still protected:
    hack its gate. Dungeon point 2 (point 1 if the group is not done by then): the Aura scene, key
    items 48 and 42; the game returns to Dun Loireag."""
    s.to_desktop()
    s.read_mail(17)
    s.until('mail 17 read', lambda: s.step_done(25, 1))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(25, 8) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.hack_gate((8, 21, 34))
    s.enter_dungeon()
    s.goto_point(2)
    if not s.play_scene(lambda: s.done(25), 'point 2'):
        s.goto_point(1)
        s.tutorial_menus(lambda: s.done(25), 'the Aura scene', timeout=300, confirm_when_locked=True)


def g26(s):
    """Top page: BBS 6/1-4 bring mail 18; mail 18 posts BBS 8/0, which gives Aqua Field back. From
    Mac Anu, Aqua Field: Bob gives Buried Pagan Fiery Sands and item (12, 15), and the game returns
    to Mac Anu."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((6, 1), (6, 2), (6, 3), (6, 4))
    s.log_out()
    s.read_mail(18)
    s.until('mail 18 read', lambda: s.step_done(26, 2))
    s.top_page()
    s.read_bbs((8, 0))
    s.until('Aqua Field\'s keywords', lambda: s.step_done(26, 3))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', MAC_ANU)  # refused when already on Mac Anu's server
    s.gate((0, 13, 26))
    s.tutorial_menus(lambda: s.done(26), 'Bob', timeout=300, confirm_when_locked=True)


def g27(s):
    """From Mac Anu, Buried Pagan Fiery Sands' dungeon, points 2 then 1: Linda gives Lonely Silent
    Great Seal, and the game returns to Mac Anu."""
    s.log_in()
    s.player_ready()
    s.cmd('change_server', MAC_ANU)  # refused when already on Mac Anu's server
    s.gate((9, 22, 35))
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.tutorial_menus(lambda: s.done(27), 'Linda', timeout=300, confirm_when_locked=True)


def g28(s):
    """From Mac Anu, Lonely Silent Great Seal's dungeon, points 2 then 1: the gouged room, key item
    47; mail 19 follows, and the game returns to Mac Anu."""
    s.log_in()
    s.player_ready()
    s.cmd('change_server', MAC_ANU)  # refused when already on Mac Anu's server
    s.gate((10, 23, 36))
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.tutorial_menus(lambda: s.done(28), 'the gouged room', timeout=300, confirm_when_locked=True)


def g29(s):
    """Desktop: mail 19 gives Great Distant Fertile Land. Dun Loireag: BlackRose joins. The
    dungeon's points 2 then 1: Meg; the game returns to Dun Loireag."""
    s.to_desktop()
    s.read_mail(19)
    s.until('mail 19 read', lambda: s.step_done(29, 3))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(29, 6) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.gate((11, 24, 37))
    s.enter_dungeon()
    s.goto_point(2)
    s.settle()
    s.goto_point(1)
    s.tutorial_menus(lambda: s.done(29), 'Meg', timeout=300, confirm_when_locked=True)


def g30(s):
    """Top page: BBS 6/5-6. Desktop: mail 20, then on the next arrival mails 21/22 (mail 21 gives
    Chosen Hopeless Nothingness). Dun Loireag: BlackRose insists on coming. The dungeon's point 2
    (the bracelet shines), then point 1: Skeith, defeated and drained; the game returns to the
    desktop."""
    s.to_desktop()
    s.top_page()
    s.read_bbs((6, 5), (6, 6))
    s.until('the BBS step', lambda: s.step_done(30, 1))
    s.log_out()  # the desktop arrival delivers mail 20
    s.read_mail(20)
    s.until('mail 20 read', lambda: s.step_done(30, 5))
    s.top_page()
    s.log_out()  # the next arrival delivers mails 21 and 22
    s.read_mail(21)
    s.until('Nothingness\'s keywords', lambda: s.step_done(30, 8))
    s.log_in()
    s.player_ready()
    s.cmd('change_server', DUN_LOIREAG)  # refused when already on Dun Loireag's server
    s.tutorial_menus(lambda: s.step_done(30, 11) and s.hook['playerReady'] == 1, 'BlackRose', confirm_when_locked=True)
    s.invite(BLACKROSE)
    s.gate((12, 25, 38))
    s.enter_dungeon()
    s.goto_point(2)
    s.tutorial_menus(lambda: s.hook['playerReady'] == 1, 'the bracelet', confirm_when_locked=True)
    s.goto_point(1)
    s.defeat(lambda: s.done(30) or s.step_done(30, 22), 'Skeith', timeout=600)
    s.until('back at the desktop', lambda: s.done(30), 300)
    # The desktop arrival plays the ending (group 31: cutscene 15, the ending text, the Vol. 1 clear)
    # (no taps: the test boot advances its text, and taps could cut into cutscene 15)
    s.until('the ending', lambda: s.done(31), 900)


SCENARIOS = {1: g1, 2: g2, 3: g3, 4: g4, 10: g10, 11: g11, 12: g12, 13: g13, 14: g14, 15: g15, 16: g16, 17: g17, 18: g18, 19: g19, 20: g20, 21: g21, 22: g22, 23: g23, 24: g24, 25: g25, 26: g26, 27: g27, 28: g28, 29: g29, 30: g30}
# Groups whose scenario ends before the group's own flag: the condition that marks the scenario done
SCENARIO_DONE = {3: lambda s: s.step_done(3, 5)}
# Groups that end in Aqua Field mid-tutorial: the next group's scenes play on that same arrival, so
# they do not log out (a player cannot save there either). Every other group ends on the desktop and
# the next starts from it.
CONTINUES_IN_FIELD = (2, 3)
# Groups without a scenario of their own: no main events between the tutorial and G10, and the
# ending (31), which G30's return to the desktop plays
NO_SCENARIO = (5, 6, 7, 8, 9, 31)
# The last group: its ending ends at the game's own clear-data save prompt, so it neither logs out
# nor saves (the Vol. 2 runner's G100 answers the prompt)
LAST_GROUP = 30


def run(story, first, last, scenarios=SCENARIOS, no_scenario=NO_SCENARIO, volume_ends=None, after_group=None):
    """Play main groups first..last in order, each ending on the desktop with a save. after_group
    (story, group), when given, runs once each group is saved (the sidequests that open there);
    it returns non-zero to stop the run."""
    volume_ends = volume_ends or {LAST_GROUP: 'Vol. 1 cleared: the game asks to save the clear data (G100 answers it)'}
    for group in range(first, last + 1):
        scenario = scenarios.get(group)
        if scenario is None:
            if group in no_scenario:
                continue
            print(f'  G{group}: no scenario yet')
            return 1
        if SCENARIO_DONE.get(group, lambda s: s.done(group))(story):
            print(f'  G{group}: already complete')
            # Its sidequests still open after it (G201 completes inside G200)
            if after_group and after_group(story, group):
                return 1
            continue
        start = time.time()
        try:
            scenario(story)
            finished = SCENARIO_DONE.get(group, lambda s: s.done(group))
            story.until(f'G{group} complete', lambda: finished(story), 120)
        except StoryError as e:
            print(f'  G{group}: {e} (event word {story.word(group):#x})')
            return 1
        print(f'  G{group}: complete in {time.time() - start:.1f}s')
        if group in volume_ends:
            print(f'  {volume_ends[group]}')
            continue
        try:
            if group not in CONTINUES_IN_FIELD:
                story.end_at_desktop()
            story.save(group)
        except StoryError as e:
            print(f'  G{group}: {e}')
            return 1
        if after_group and after_group(story, group):
            return 1
    return 0
