"""Aura: the .hack PC port's Archipelago world. All four volumes.

The Volumes option picks what a slot plays (data.py's SETS): one volume, or several in a
row. Shuffled: the items the volumes' events give the player, their event areas'
keywords (the tutorial's stay) and member addresses, and their dungeons' Gott Statues
and chests. Logic follows the event chain: an event's gifts need the keyword of every
area the story enters before it, and the virus cores of the protected ones (gates use
them up, so a later one can need a second); a statue or chest needs its area's keyword
and cores, and the story up to where its server opens. Options add Data Drain (held back from
the bracelet's event: everything after it needs it), Progressive Sprint and traps.
The game data comes from data.py, which archipelago/export_world.py writes.
"""

from collections import Counter
from dataclasses import dataclass

from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from Options import Choice, DefaultOnToggle, PerGameCommonOptions, Range
from worlds.AutoWorld import WebWorld, World

from .data import FILLER, FILLER_ID, FILLERS, ITEMS, LOCATIONS, SETS

GAME = "Aura"
VICTORY = "Victory"

# Abilities (category 18) and traps (category 19): the game's client knows these ids.
DATA_DRAIN = "Data Drain"
SPRINT = "Progressive Sprint"
ABILITIES = {DATA_DRAIN: 18001, SPRINT: 18002}
TRAPS = {"Poison Trap": 19001, "Paralysis Trap": 19002, "Slow Trap": 19003, "Sleep Trap": 19004,
         "Confusion Trap": 19005, "Curse Trap": 19006}

CLASSIFICATION = {
    "progression": ItemClassification.progression,
    "useful": ItemClassification.useful,
    "filler": ItemClassification.filler,
}


class AuraItem(Item):
    game = GAME


class AuraLocation(Location):
    game = GAME


class Volumes(Choice):
    """Which volumes this slot plays; the last one's ending is the goal.
    Vol 1: from a new game, or a save in Vol. 1.
    Vol 1 and 2: the same, and on through Vol. 2.
    Vol 2: Vol. 2's checks and items only, for a save that has finished Vol. 1.
    Vol 1 to 3: from a new game, or a save in Vol. 1, on through Vol. 3.
    Vol 2 and 3: for a save that has finished Vol. 1, on through Vol. 3.
    Vol 3: Vol. 3's checks and items only, for a save that has finished Vol. 2.
    Vol 1 to 4: from a new game, or a save in Vol. 1, on through Vol. 4.
    Vol 2 to 4: for a save that has finished Vol. 1, on through Vol. 4.
    Vol 3 and 4: for a save that has finished Vol. 2, on through Vol. 4.
    Vol 4: Vol. 4's checks and items only, for a save that has finished Vol. 3."""
    display_name = "Volumes"
    option_vol_1 = 0
    option_vol_1_and_2 = 1
    option_vol_2 = 2
    option_vol_1_to_3 = 3
    option_vol_2_and_3 = 4
    option_vol_3 = 5
    option_vol_1_to_4 = 6
    option_vol_2_to_4 = 7
    option_vol_3_and_4 = 8
    option_vol_4 = 9
    default = 0


class ShuffleDataDrain(DefaultOnToggle):
    """The bracelet's event (MG0150) gives Kite no Data Drain: it's an item somewhere in the
    multiworld, and everything after that event needs it. It does nothing without
    Vol. 1: Kite has Data Drain by then."""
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
    volumes: Volumes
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
    location_name_to_id = dict(LOCATIONS)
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
        "Milestones": {name for name, id in LOCATIONS.items() if 32000000 <= id < 40000000},
        "Keywords": {name for name in LOCATIONS if ": Keyword: " in name},
        "Member Addresses": {name for name in LOCATIONS if ": Member Address: " in name},
    }

    @property
    def set(self) -> dict:
        """What this slot's volumes hold (data.py)."""
        return SETS[self.options.volumes.current_key]

    @property
    def drain(self) -> bool:
        """Whether Data Drain is an item: the option, where the bracelet's event is played."""
        return bool(self.options.shuffle_data_drain) and self.set["drain"]

    @property
    def goal_name(self) -> str:
        return f"Vol. {self.set['ending'] // 100 + 1} ending"

    def create_item(self, name: str) -> AuraItem:
        if name in ITEMS:
            # (an item of another set can still come from start_inventory or an item link)
            tables = [self.set["items"]] + [s["items"] for s in SETS.values()]
            kind = CLASSIFICATION[next(t[name][1] for t in tables if name in t)]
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
        for name in self.set["locations"]:
            menu.locations.append(AuraLocation(self.player, name, LOCATIONS[name], menu))
        ending = AuraLocation(self.player, self.goal_name, None, menu)
        ending.place_locked_item(AuraItem(VICTORY, ItemClassification.progression, None, self.player))
        menu.locations.append(ending)
        self.multiworld.regions.append(menu)

    def create_items(self) -> None:
        pool = [self.create_item(name) for name, (count, _) in self.set["items"].items()
                for _ in range(count)]
        if self.drain:
            pool.append(self.create_item(DATA_DRAIN))
        if self.options.progressive_sprint:
            pool += [self.create_item(SPRINT) for _ in range(2)]
        # (statues whose treasure the game rolls, and the rest: filler and traps)
        pool += [self.create_item(self.get_filler_item_name())
                 for _ in range(len(self.set["locations"]) - len(pool))]
        self.multiworld.itempool += pool

    def set_rules(self) -> None:
        player = self.player

        def rule(needs: list, after_drain: bool):
            counts = Counter(needs)  # (an item needed twice is listed twice)
            if after_drain and self.drain:
                counts[DATA_DRAIN] = 1
            return lambda state: state.has_all_counts(counts, player)

        for name, (after_drain, needs) in self.set["locations"].items():
            if needs or after_drain:
                self.multiworld.get_location(name, player).access_rule = rule(needs, after_drain)
        # (every ending comes after the bracelet's event)
        self.multiworld.get_location(self.goal_name, player).access_rule = rule(self.set["goal_needs"], True)
        self.multiworld.completion_condition[player] = lambda state: state.has(VICTORY, player)

    def fill_slot_data(self) -> dict:
        # The game works out location ids from its own numbers (see export_world.py);
        # this tells it which volume's ending is the goal and which areas' keywords it
        # holds back (they come from the room instead).
        ending = self.set["ending"]
        return {"volume": ending // 100 + 1, "volumes": self.options.volumes.current_key, "ending_group": ending,
                "keywords": self.set["keywords"], "members": self.set["members"],
                "data_drain": int(self.drain), "data_version": 6}
