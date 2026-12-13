"""Raising a party member's friendship with gifts, as a player does through the member's menu
(Talk, Trade, Present): ccMenuCtrl::PresentMenu case 6 values a gift and adds friendship by tier.
The plan is made from the running game (Kite's bag, the members' bags and equipment) and the shop
stock in the source tables; the runner then buys at a town's weapon shop and gives in a field.

Gift values (PresentMenu): price * the member's trade rate / 10. An item on the member's wanted list
(spcTradeLimitList) is worth 50000 unless they hold or wear one. Equipment counts only by how much it
beats the member's best of that kind (a weapon: of their job's kind), against thresholds -3000, 0,
1000 and 3000; anything else against 100, 5000, 10000 and 20000. Below each: +1, +10, +20, +50;
above the last: +100.
"""
import re
from pathlib import Path

from story_vol1 import MAKE_ROOM_EQUIPMENT, MENU_IDLE_IDS, PORTAL_CLEAR_SECONDS, StoryError

SRC = Path(__file__).resolve().parents[2] / 'game'  # (the port: tools/runner/ beside game/, the decomp's tree)
FRIENDSHIP_MAX = 1000  # Vol. 4's cap (ccSaveData::AddFriendship)
SAVE_ITEMS = 0x30  # ccSaveData::itemList[18][40]
SPC_PARAM, SPC_SIZE = 0x7488, 0xDC  # ccSaveData::spcParam[18]
SPC_EQUIPMENT, SPC_JOB, SPC_FRIENDSHIP = 0xC8, 0xD8, 0xDA
BAG_SLOTS = 40
KEY_ITEMS = 15  # no bag slot: never a gift
EQUIPMENT_THRESHOLDS = (-3000, 0, 1000, 3000)
ITEM_THRESHOLDS = (100, 5000, 10000, 20000)
TIERS = (1, 10, 20, 50)
TOP_TIER = 100
WANTED_VALUE = 50000
ITEM_TABLES = ('itemTblR', 'itemTblD', 'itemTblU', 'itemTblX', 'itemTblT', 'itemTblE')  # categories 10-15
EQUIP_TABLES = ('equipmentWeapon1Tbl', 'equipmentWeapon2Tbl', 'equipmentWeapon3Tbl', 'equipmentWeapon4Tbl',
                'equipmentWeapon5Tbl', 'equipmentWeapon6Tbl', 'equipmentHeadTbl', 'equipmentBodyTbl',
                'equipmentArmTbl', 'equipmentLegTbl')  # categories 0-9
WEAPON_KINDS = 6
# PresentMenu's pages (SetItemList): 0 consumables (10, 13), 1-3 categories 11, 12, 14, 4 equipment
PRESENT_PAGES = ((10, 13), (11,), (12,), (14,), tuple(range(10)))


def _block(src, name):
    i = src.index('{', src.index(name))
    depth = 0
    for j in range(i, len(src)):
        depth += {'{': 1, '}': -1}.get(src[j], 0)
        if depth == 0:
            return src[i:j + 1]
    raise ValueError(name)


def _tables():
    items = {}  # (category, id) -> (name, price, level)
    item_src = (SRC / 'include/source/itemtbl_text.inc').read_text(encoding='latin-1')
    for category, table in enumerate(ITEM_TABLES, 10):
        rows = re.finditer(r'\{ "([^"]*)", \'\w+\', -?\d+, (-?\d+),', _block(item_src, f'ccItemParam {table}[]'))
        for i, m in enumerate(rows):
            items[category, i] = (m.group(1), int(m.group(2)), 0)
    equip_src = (SRC / 'include/source/equiptbl_text.inc').read_text(encoding='latin-1')
    equip_src = re.sub(r',\s*\n\s*', ', ', equip_src)  # (the port's tree: a row over several lines)
    for category, table in enumerate(EQUIP_TABLES):
        rows = re.finditer(r'\{ "([^"]*)", (?:"[^"]*"|nullptr|0), -?\d+, .*?\'\w+\', (-?\d+), \{ [^}]*\}, (-?\d+),',
                           _block(equip_src, f'ccEquipmentParam {table}[]'))
        for i, m in enumerate(rows):
            items[category, i] = (m.group(1), int(m.group(3)), int(m.group(2)))
    trade_src = (SRC / 'src/source/tradelst.cpp').read_text(encoding='latin-1')
    rates = [[int(x) for x in r.split(',')] for r in re.findall(r'\{ ([-\d, ]+) \}', _block(trade_src, 'spcTradeRateTbl2['))]
    wanted = []
    for row in re.findall(r'\{ (\{ -?\d+, -?\d+, -?\d+ \}(?:,\s*\{ -?\d+, -?\d+, -?\d+ \})*),?\s*\}',
                          _block(trade_src, 'spcTradeLimitList[')):
        wanted.append({(int(c), int(i)) for i, c, _ in re.findall(r'\{ (-?\d+), (-?\d+), (-?\d+) \}', row)})
    return items, rates, wanted


ITEMS, RATES, WANTED = _tables()


def shop_stock(kind, server):
    """A town shop's stock in its list order (BuyMenu's rows): kind 'equip', 'item' or 'magic'."""
    src = (SRC / 'src/source/shoplist.cpp').read_text()
    names = [n.strip() for n in re.search(kind + r'ShopItemList\[[^\]]*\] = \{([^}]*)\}', src).group(1).split(',') if n.strip()]
    body = re.search(r'static int ' + names[server] + r'\[ShopStockSlots\] = \{([^}]*)\}', src).group(1)
    for macro in re.findall(r'#define (\w+)\s*\\?\s*\n?\s*([^\n]*0x[^\n]*)', src):
        body = body.replace(macro[0], macro[1])
    stock = []
    for value in re.findall(r'0x[0-9A-Fa-f]+|-1', body):
        if value == '-1':
            break
        v = int(value, 16)
        stock.append((v >> 16, v & 0xFFFF))
    return stock


def item_name(item):
    return ITEMS.get(item, ('?',))[0]


def price(item):
    return ITEMS.get(item, ('', 0, 0))[1]


def trade_rate(table, category, item_id):
    """ccGetItemTradeRate."""
    if 10 <= category <= 14:
        return table[category - 10]
    if 6 <= category <= 9:
        return {1: table[5], 2: table[6], 3: table[7]}.get(ITEMS.get((category, item_id), ('', 0, 0))[2], 10)
    if 0 <= category < WEAPON_KINDS:
        return table[8 + category]
    return 10


class Member:
    """A party member's state the gift value reads: job, equipment, bag (a snapshot, updated as
    gifts land)."""

    def __init__(self, member_id, job, equipment, bag, friendship):
        self.id, self.job, self.friendship = member_id, job, friendship
        self.head, self.body, self.arm, self.leg, self.weapon = equipment
        self.bag = dict(bag)  # (category, id) -> count

    def worn(self, category):
        return {6: self.head, 7: self.body, 8: self.arm, 9: self.leg}.get(category, self.weapon)

    def gift_value(self, item):
        """PresentMenu case 6: the friendship one of `item` adds."""
        category, item_id = item
        table = RATES[self.id - 1]
        value = price(item) * trade_rate(table, category, item_id) // 10
        kind = category
        if item in WANTED[self.id - 1] and not self.bag.get(item) and not (category < 10 and self.worn(category) == item_id):
            kind, value = -1, WANTED_VALUE
        thresholds = ITEM_THRESHOLDS
        if 0 <= kind < 10:
            if kind < WEAPON_KINDS:
                kind = self.job
            best, best_id = 0, -1
            for (c, i), n in self.bag.items():
                if c == kind and n > 0 and price((c, i)) > best:
                    best, best_id = price((c, i)), i
            if price((kind, self.worn(kind))) > best:
                best, best_id = price((kind, self.worn(kind))), self.worn(kind)
            value -= best * trade_rate(table, kind, best_id) // 10
            thresholds = EQUIPMENT_THRESHOLDS
        for limit, tier in zip(thresholds, TIERS):
            if value < limit:
                return tier
        return TOP_TIER


def plan(kite_bag, members, stock):
    """Greedy: each gift is the one worth most to that member (the cheapest of that worth), from
    Kite's bag first, else bought from `stock`, until every member reaches FRIENDSHIP_MAX. Returns
    (purchases {item: count}, gifts [(member id, item)])."""
    bag = {item: n for item, n in kite_bag.items() if item[0] != KEY_ITEMS}
    purchases, gifts = {}, []
    for member in members:
        friendship = member.friendship
        while friendship < FRIENDSHIP_MAX:
            options = [(member.gift_value(item), 0, item) for item, n in bag.items() if n > 0]
            options += [(member.gift_value(item), price(item), item) for item in stock]
            tier, cost, item = max(options, key=lambda o: (o[0], -o[1]))
            if cost == 0 and bag.get(item, 0) > 0:
                bag[item] -= 1
            else:
                purchases[item] = purchases.get(item, 0) + 1
            member.bag[item] = member.bag.get(item, 0) + 1  # the gift lands in the member's bag
            friendship += tier
            gifts.append((member.id, item))
    return purchases, gifts


def present_position(kite_bag_order, item):
    """PresentMenu's page and row for `item`: SetItemList keeps the bag's own order per page."""
    for page, categories in enumerate(PRESENT_PAGES):
        if item[0] in categories:
            rows = [it for it in kite_bag_order if it[0] in categories]
            return page, rows.index(item)
    raise ValueError(item)


# -- driving the game ------------------------------------------------------------------------------
# The menus: kMenuSpc (a party member's: Talk, Trade, Present), kMenuVender (a shop's: Talk, Buy,
# Sell), kMenuPresent and kMenuBuy (menu.h order)
MENU_SPC, MENU_VENDER, MENU_PRESENT, MENU_BUY = 21, 24, 50, 52
SPC_PRESENT_ROW = 2  # defSpcMenu: Talk, Trade, Present
VENDER_BUY_ROW = 1  # defVenderMenu: Talk, Buy, Sell
TARGET_SHOP = 8  # target type of a weapon shop (base type 0x100)
TARGET_MEMBER = 2  # target type of a party member (base type 6)
WEAPON_SHOPS = {0: 0, 1: 5, 2: 11, 3: 17, 4: 23}  # town (server) -> its weapon shop's target code (npctbl)
PAD_UP, PAD_DOWN, PAD_R1 = 0x1000, 0x4000, 0x8
MENU_STEP_FRAMES = 10  # a menu's window animation between inputs
MAX_CURSOR_TAPS = 60
GIFT_ATTEMPTS = 3  # a gift an enemy interrupts is tried again after the fight


def _byte(s, addr):
    return s.r32(addr & ~3) >> 8 * (addr & 3) & 0xFF


def _short(s, addr):
    v = s.r32(addr & ~3) >> 8 * (addr & 2) & 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def _save(s):
    return s.r32(s.save_data)


def read_bag(s, who=0):
    """A bag in the running game, in its slot order: [((category, id), count)]."""
    base = _save(s) + SAVE_ITEMS + who * BAG_SLOTS * 4
    out = []
    for k in range(BAG_SLOTS):
        word = s.r32(base + 4 * k)
        item_id, category, count = word & 0xFFFF, word >> 16 & 0xFF, word >> 24 & 0xFF
        if item_id < 0x8000 and category < 0x80:
            out.append(((category, item_id), count))
    return out


def read_member(s, member_id):
    base = _save(s) + SPC_PARAM + SPC_SIZE * member_id
    equipment = [_short(s, base + SPC_EQUIPMENT + 2 * k) for k in range(5)]
    return Member(member_id, _short(s, base + SPC_JOB), equipment, dict(read_bag(s, member_id)),
                  _short(s, base + SPC_FRIENDSHIP))


def friendship(s, member_id):
    return _short(s, _save(s) + SPC_PARAM + SPC_SIZE * member_id + SPC_FRIENDSHIP)


def _wait(s, desc, cond, timeout=10):
    """Wait without Story.until's menu handling, which cancels a party member's menu as stray."""
    if not s.wait(desc, cond, timeout, s.hook):
        raise StoryError(f'timed out: {desc} (menu {s.hook["menuId"]})')


def _press(s, button):
    s.hook['padTap'] = button
    s.wait('', lambda: s.hook['padTap'] == 0, 10, s.hook)
    s.settle(MENU_STEP_FRAMES)


def _cursor_to(s, field, target, forward, back):
    for _ in range(MAX_CURSOR_TAPS):
        if s.hook[field] == target:
            return
        _press(s, forward if s.hook[field] < target else back)
    raise StoryError(f'menu {s.hook["menuId"]}: {field} stuck at {s.hook[field]}, wanted {target}')


def _open(s, type_, code, menu, desc):
    """The action button on a target, then wait for its menu."""
    s.player_ready()
    s.until(desc, lambda: s.cmd('action_button', type_ << 16 | code) == 1, 30)
    _wait(s, f'{desc}: menu {menu}', lambda: s.hook['menuId'] == menu)
    s.settle(MENU_STEP_FRAMES)


def _close_menus(s):
    """Cancel back out until no menu is open."""
    for _ in range(MAX_CURSOR_TAPS):
        if s.hook['menuId'] in MENU_IDLE_IDS and s.hook['playerReady'] == 1:
            return
        _press(s, s.hook['padCancel'])
    raise StoryError(f'menu {s.hook["menuId"]} did not close')


def buy(s, town, purchases):
    """The town's weapon shop: Buy, each item's row, its count (Up adds one), OK and Yes."""
    stock = shop_stock('equip', town)
    _open(s, TARGET_SHOP, WEAPON_SHOPS[town], MENU_VENDER, 'the weapon shop')
    _cursor_to(s, 'menuSelect', VENDER_BUY_ROW, PAD_DOWN, PAD_UP)
    _press(s, s.hook['padOk'])
    _wait(s, 'the shop list', lambda: s.hook['menuId'] == MENU_BUY)
    s.settle(MENU_STEP_FRAMES)
    for item, count in purchases.items():
        held = dict(read_bag(s)).get(item, 0)
        _cursor_to(s, 'menuSelect', stock.index(item), PAD_DOWN, PAD_UP)
        _press(s, s.hook['padOk'])  # the count, from 1
        for _ in range(count - 1):
            _press(s, PAD_UP)
        _press(s, s.hook['padOk'])  # "Buy n for ... GP?"
        _press(s, s.hook['padOk'])  # Yes
        _wait(s, f'bought {count} {item_name(item)}', lambda: dict(read_bag(s)).get(item, 0) >= held + count)
        s.settle(MENU_STEP_FRAMES)  # back to the list (BuyMenu case 5)
        print(f'  bought {count} {item_name(item)}', flush=True)
    _close_menus(s)


def give(s, member_id, item):
    """The member's menu: Present, the item's page and row, count 1, OK, Yes, then their reply."""
    before = friendship(s, member_id)
    order = [it for it, _ in read_bag(s)]
    page, row = present_position(order, item)
    _open(s, TARGET_MEMBER, member_id, MENU_SPC, f'member {member_id}')
    _cursor_to(s, 'menuSelect', SPC_PRESENT_ROW, PAD_DOWN, PAD_UP)
    _press(s, s.hook['padOk'])
    _wait(s, 'the present list', lambda: s.hook['menuId'] == MENU_PRESENT)
    s.settle(MENU_STEP_FRAMES)
    for _ in range(len(PRESENT_PAGES)):
        if s.hook['menuPage'] == page:
            break
        _press(s, PAD_R1)
    _cursor_to(s, 'menuSelect', row, PAD_DOWN, PAD_UP)
    _press(s, s.hook['padOk'])  # the count: 1
    _press(s, s.hook['padOk'])  # "Give 1 ...?"
    _press(s, s.hook['padOk'])  # Yes
    # The reply and the hand-over message close with OK
    for _ in range(MAX_CURSOR_TAPS):
        if s.hook['menuId'] in MENU_IDLE_IDS and s.hook['playerReady'] == 1:
            break
        _press(s, s.hook['padOk'])
    after = friendship(s, member_id)
    if after <= before and before < FRIENDSHIP_MAX:
        raise StoryError(f'giving {item_name(item)} to {member_id} left friendship at {after}')
    print(f'  gave {item_name(item)} to {member_id}: friendship {before} -> {after}', flush=True)



def raise_friendship(s, town, members, words):
    """From `town`: plan the gifts, buy what the bag lacks at the weapon shop, invite `members` and
    gate to the field `words`, give, and back to the desktop."""
    s.player_ready()
    state = [read_member(s, m) for m in members]
    if all(m.friendship >= FRIENDSHIP_MAX for m in state):
        return
    purchases, gifts = plan(dict(read_bag(s)), [read_member(s, m) for m in members], shop_stock('equip', town))
    for _ in range(3):  # (the port: a new plan after making room can want other new kinds)
        held = dict(read_bag(s))
        new_kinds = sum(1 for item in purchases if item not in held)
        if new_kinds <= BAG_SLOTS - len(held):
            break
        s.cmd('make_room', new_kinds | MAKE_ROOM_EQUIPMENT)  # as a player clears the bag before shopping
        purchases, gifts = plan(dict(read_bag(s)), [read_member(s, m) for m in members], shop_stock('equip', town))
    cost = sum(price(item) * n for item, n in purchases.items())
    print(f'  gift plan: {len(gifts)} gifts, buying {sum(purchases.values())} items for {cost} GP', flush=True)
    if purchases:
        buy(s, town, purchases)
    s.invite(*members)
    s.gate(words, clear_bag=False)  # the gifts were just bought
    # A member's menu closes in battle (SpcMenu): clear the field first, as a player would
    s.clear_enemies(desc='the gift field', timeout=PORTAL_CLEAR_SECONDS)
    for member_id, item in gifts:
        held = dict(read_bag(s)).get(item, 0)
        for attempt in range(GIFT_ATTEMPTS):
            if friendship(s, member_id) >= FRIENDSHIP_MAX or (attempt and dict(read_bag(s)).get(item, 0) < held):
                break  # done, or the interrupted gift had already been handed over
            try:
                give(s, member_id, item)
                if dict(read_bag(s)).get(item, 0) >= held:
                    raise StoryError(f'{item_name(item)} still in the bag')
                break
            except StoryError as e:
                if attempt == GIFT_ATTEMPTS - 1:
                    raise
                print(f'  the gift was interrupted ({e}): fighting, then again', flush=True)
                _close_menus(s)
                s.clear_enemies(desc='enemies near the party', timeout=PORTAL_CLEAR_SECONDS)
    short = {m: friendship(s, m) for m in members if friendship(s, m) < FRIENDSHIP_MAX}
    if short:
        raise StoryError(f'friendship still short after the gifts: {short}')
    s.end_at_desktop()
