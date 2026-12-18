"""Aura: the .hack PC port's Archipelago world. Vol. 1.

Shuffled: the items Vol. 1's events give the player, the Delta server's area
keywords (the tutorial's stay), and the Gott Statue treasure of each event area's
dungeon. Logic follows the event chain: an event's gifts need the keyword of every
area the story enters before it, and the virus cores of the protected ones; a
statue needs its area's keyword and cores. Options add Data Drain (held back from
the bracelet's event: everything after it needs it), Progressive Sprint and traps.
The game data comes from data.py, which archipelago/export_world.py writes.
"""

from dataclasses import dataclass

from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from Options import DefaultOnToggle, PerGameCommonOptions, Range
from worlds.AutoWorld import WebWorld, World

from .data import (DRAIN_GROUPS, ENDING_GROUP, FILLER, FILLER_ID, FILLERS, GOAL_NEEDS, ITEMS, KEYWORD_CODES,
                   LOCATIONS, MEMBER_CODES, VOLUME)

GAME = "Aura"
VICTORY = "Victory"
VICTORY_LOCATION = f"Vol. {VOLUME} ending"

# Abilities (category 18) and traps (category 19): the game's client knows these ids.
DATA_DRAIN = "Data Drain"
SPRINT = "Progressive Sprint"
ABILITIES = {DATA_DRAIN: 18001, SPRINT: 18002}
TRAPS = {"Poison Trap": 19001, "Paralysis Trap": 19002, "Slow Trap": 19003, "Sleep Trap": 19004,
         "Confusion Trap": 19005, "Curse Trap": 19006}
DRAIN_MILESTONES = range(34000000, 35000000)

CLASSIFICATION = {
    "progression": ItemClassification.progression,
    "useful": ItemClassification.useful,
    "filler": ItemClassification.filler,
}


class AuraItem(Item):
    game = GAME


class AuraLocation(Location):
    game = GAME


class ShuffleDataDrain(DefaultOnToggle):
    """The bracelet's event (MG0150) gives Kite no Data Drain: it's an item somewhere in the
    multiworld, and everything after that event needs it."""
    display_name = "Shuffle Data Drain"


class ProgressiveSprint(DefaultOnToggle):
    """Two Progressive Sprint items. With one, L3 (F on the keyboard) turns on a run 1.3 times
    as fast; with both, 1.75 times, the Speed Charm's speed."""
    display_name = "Progressive Sprint"


class TrapPercentage(Range):
    """How much of the filler is traps: poison, paralysis, slow, sleep, confusion or curse on
    Kite, once he's next in a field."""
    display_name = "Trap Percentage"
    range_start = 0
    range_end = 100
    default = 10


@dataclass
class AuraOptions(PerGameCommonOptions):
    shuffle_data_drain: ShuffleDataDrain
    progressive_sprint: ProgressiveSprint
    trap_percentage: TrapPercentage


class AuraWeb(WebWorld):
    theme = "dirt"
    tutorials = [Tutorial(
        "Multiworld Setup Guide",
        "Setting up Aura to play in an Archipelago multiworld.",
        "English",
        "setup_en.md",
        "setup/en",
        ["den"],
    )]


class AuraWorld(World):
    """
    Aura is a PC port of the .hack games: an offline "online game" where you play
    Kite, a new player of The World who sets out to find what happened to a friend.
    """

    game = GAME
    web = AuraWeb()
    options_dataclass = AuraOptions
    options: AuraOptions
    origin_region_name = "Menu"

    item_name_to_id = ({name: v[0] for name, v in ITEMS.items()} | {FILLER: FILLER_ID}
                       | {name: v[0] for name, v in FILLERS.items()} | ABILITIES | TRAPS)
    location_name_to_id = {name: v[0] for name, v in LOCATIONS.items()}
    item_name_groups = {
        "Virus Cores": {name for name in ITEMS if name.startswith("Virus Core")},
        "Keywords": {name for name in ITEMS if name.startswith("Keyword: ")},
        "Member Addresses": {name for name in ITEMS if name.startswith("Member Address: ")},
        "Abilities": set(ABILITIES),
        "Traps": set(TRAPS),
    }
    location_name_groups = {
        "Gott Statues": {name for name in LOCATIONS if name.startswith("Gott Statue: ")},
        "Chests": {name for name in LOCATIONS if name.startswith("Chest ")},
        "Milestones": {name for name, (id, _, _) in LOCATIONS.items() if 32000000 <= id < 40000000},
        "Keywords": {name for name in LOCATIONS if ": Keyword: " in name},
        "Member Addresses": {name for name in LOCATIONS if ": Member Address: " in name},
    }

    def create_item(self, name: str) -> AuraItem:
        if name in ITEMS:
            kind = CLASSIFICATION[ITEMS[name][3]]
        elif name == DATA_DRAIN:
            kind = ItemClassification.progression
        elif name == SPRINT:
            kind = ItemClassification.useful
        elif name in TRAPS:
            kind = ItemClassification.trap
        else:
            kind = ItemClassification.filler
        return AuraItem(name, kind, self.item_name_to_id[name], self.player)

    def get_filler_item_name(self) -> str:
        if self.random.randrange(100) < self.options.trap_percentage.value:
            return self.random.choice(sorted(TRAPS))
        names = list(FILLERS)
        return self.random.choices(names, weights=[FILLERS[n][1] for n in names])[0]

    def create_regions(self) -> None:
        menu = Region(self.origin_region_name, self.player, self.multiworld)
        for name, (id, _, _) in LOCATIONS.items():
            menu.locations.append(AuraLocation(self.player, name, id, menu))
        ending = AuraLocation(self.player, VICTORY_LOCATION, None, menu)
        ending.place_locked_item(AuraItem(VICTORY, ItemClassification.progression, None, self.player))
        menu.locations.append(ending)
        self.multiworld.regions.append(menu)

    def create_items(self) -> None:
        pool = [self.create_item(name) for name, (_, _, count, _) in ITEMS.items() for _ in range(count)]
        if self.options.shuffle_data_drain:
            pool.append(self.create_item(DATA_DRAIN))
        if self.options.progressive_sprint:
            pool += [self.create_item(SPRINT) for _ in range(2)]
        # (statues whose treasure the game rolls, and the rest: filler and traps)
        pool += [self.create_item(self.get_filler_item_name()) for _ in range(len(LOCATIONS) - len(pool))]
        self.multiworld.itempool += pool

    def set_rules(self) -> None:
        player = self.player
        drain = bool(self.options.shuffle_data_drain)
        for name, (id, group, needs) in LOCATIONS.items():
            if drain and (group in DRAIN_GROUPS or id in DRAIN_MILESTONES):
                needs = needs + [DATA_DRAIN]
            if needs:
                self.multiworld.get_location(name, player).access_rule = \
                    lambda state, needs=tuple(needs): state.has_all(needs, player)
        goal = GOAL_NEEDS + ([DATA_DRAIN] if drain and ENDING_GROUP in DRAIN_GROUPS else [])
        self.multiworld.get_location(VICTORY_LOCATION, player).access_rule = \
            lambda state: state.has_all(goal, player)
        self.multiworld.completion_condition[player] = lambda state: state.has(VICTORY, player)

    def fill_slot_data(self) -> dict:
        # The game works out location ids from its own numbers (see export_world.py);
        # this tells it which volume's ending is the goal and which areas' keywords it
        # holds back (they come from the room instead).
        return {"volume": VOLUME, "ending_group": ENDING_GROUP, "keywords": KEYWORD_CODES, "members": MEMBER_CODES,
                "data_drain": int(bool(self.options.shuffle_data_drain)), "data_version": 4}
