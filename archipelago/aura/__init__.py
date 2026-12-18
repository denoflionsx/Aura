"""Aura: the .hack PC port's Archipelago world. First version: Vol. 1, items only.

The items Vol. 1's events give the player are shuffled. Event areas, treasure and
Data Drain stay as they are. Logic follows the event chain: an event's gifts need
the virus cores of every protected area the story has to gate hack before it.
The game data comes from data.py, which archipelago/export_world.py writes.
"""

from dataclasses import dataclass

from BaseClasses import Item, ItemClassification, Location, Region, Tutorial
from Options import PerGameCommonOptions
from worlds.AutoWorld import WebWorld, World

from .data import ENDING_GROUP, FILLER, FILLER_ID, GOAL_NEEDS, ITEMS, LOCATIONS, VOLUME

GAME = "Aura"
VICTORY = "Victory"
VICTORY_LOCATION = f"Vol. {VOLUME} ending"

CLASSIFICATION = {
    "progression": ItemClassification.progression,
    "useful": ItemClassification.useful,
    "filler": ItemClassification.filler,
}


class AuraItem(Item):
    game = GAME


class AuraLocation(Location):
    game = GAME


@dataclass
class AuraOptions(PerGameCommonOptions):
    pass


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

    item_name_to_id = {name: v[0] for name, v in ITEMS.items()} | {FILLER: FILLER_ID}
    location_name_to_id = {name: v[0] for name, v in LOCATIONS.items()}
    item_name_groups = {"Virus Cores": {name for name in ITEMS if name.startswith("Virus Core")}}

    def create_item(self, name: str) -> AuraItem:
        if name == FILLER:
            kind = ItemClassification.filler
        else:
            kind = CLASSIFICATION[ITEMS[name][3]]
        return AuraItem(name, kind, self.item_name_to_id[name], self.player)

    def get_filler_item_name(self) -> str:
        return FILLER

    def create_regions(self) -> None:
        menu = Region(self.origin_region_name, self.player, self.multiworld)
        for name, (id, _, _) in LOCATIONS.items():
            menu.locations.append(AuraLocation(self.player, name, id, menu))
        ending = AuraLocation(self.player, VICTORY_LOCATION, None, menu)
        ending.place_locked_item(AuraItem(VICTORY, ItemClassification.progression, None, self.player))
        menu.locations.append(ending)
        self.multiworld.regions.append(menu)

    def create_items(self) -> None:
        for name, (_, _, count, _) in ITEMS.items():
            for _ in range(count):
                self.multiworld.itempool.append(self.create_item(name))

    def set_rules(self) -> None:
        player = self.player
        for name, (_, _, needs) in LOCATIONS.items():
            if needs:
                self.multiworld.get_location(name, player).access_rule = \
                    lambda state, needs=tuple(needs): state.has_all(needs, player)
        self.multiworld.get_location(VICTORY_LOCATION, player).access_rule = \
            lambda state: state.has_all(GOAL_NEEDS, player)
        self.multiworld.completion_condition[player] = lambda state: state.has(VICTORY, player)

    def fill_slot_data(self) -> dict:
        # The game works out location ids from its own numbers (see export_world.py);
        # this tells it which volume's ending is the goal.
        return {"volume": VOLUME, "ending_group": ENDING_GROUP, "data_version": 1}
