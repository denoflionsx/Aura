from . import AuraTestBase
from .. import ABILITIES, TRAPS
from ..data import FILLERS, ITEMS, LOCATIONS, SETS

VOL1, BOTH, VOL2 = SETS["vol_1"], SETS["vol_1_and_2"], SETS["vol_2"]
ALL3, VOL3 = SETS["vol_1_to_3"], SETS["vol_3"]
ALL4, VOL4 = SETS["vol_1_to_4"], SETS["vol_4"]
GOAL_NEEDS, KEYWORD_CODES, MEMBER_CODES = VOL1["goal_needs"], VOL1["keywords"], VOL1["members"]


def needs(st: dict, name: str) -> list:
    return st["locations"][name][1]


class TestVirusCores(AuraTestBase):
    def test_story_after_the_first_protected_area_needs_virus_core_m(self) -> None:
        after = [name for name, (_, items) in VOL1["locations"].items() if "Virus Core M" in items]
        self.assertTrue(after)
        self.assertAccessDependency(after, [["Virus Core M"]], only_check_listed=True)

    def test_events_before_any_gate_need_nothing(self) -> None:
        free = [name for name, (drain, items) in VOL1["locations"].items() if not items and not drain]
        self.assertTrue(free)
        for name in free:
            self.assertTrue(self.can_reach_location(name), name)

    def test_the_ending_needs_the_story_cores_and_keywords(self) -> None:
        self.assertIn("Virus Core M", GOAL_NEEDS)
        self.assertIn("Virus Core O", GOAL_NEEDS)
        self.assertIn("Keyword: Closed Oblivious Twin Hills", GOAL_NEEDS)
        self.assertBeatable(False)
        self.collect_by_name(GOAL_NEEDS)
        self.assertBeatable(False)  # (and Data Drain: shuffled by default)
        self.collect_by_name(["Data Drain"])
        self.assertBeatable(True)


class TestKeywords(AuraTestBase):
    def test_every_keyword_is_progression_and_once_in_the_pool(self) -> None:
        names = [item.name for item in self.multiworld.itempool if item.player == self.player]
        for code in KEYWORD_CODES:
            keyword = next(n for n, v in ITEMS.items() if v[1] == (16, code))
            self.assertEqual(names.count(keyword), 1, keyword)
            self.assertTrue(self.world.create_item(keyword).advancement, keyword)

    def test_the_tutorial_keyword_stays(self) -> None:
        self.assertNotIn(14, KEYWORD_CODES)  # Aqua Field: the tutorial's
        self.assertTrue(self.can_reach_location("Gott Statue: Bursting Passed Over Aqua Field"))

    def test_a_statue_needs_its_keyword(self) -> None:
        statue = "Gott Statue: Expansive Haunted Sea of Sand"
        self.assertAccessDependency([statue], [["Keyword: Expansive Haunted Sea of Sand"]], only_check_listed=True)

    def test_a_protected_statue_needs_its_core_too(self) -> None:
        statue = "Gott Statue: Closed Oblivious Twin Hills"
        self.assertFalse(self.can_reach_location(statue))
        self.collect_by_name(["Keyword: Closed Oblivious Twin Hills"])
        self.assertFalse(self.can_reach_location(statue))
        self.collect_by_name(["Virus Core M"])
        self.assertTrue(self.can_reach_location(statue))

    def test_the_story_after_holy_ground_needs_its_keyword(self) -> None:
        self.assertAccessDependency(["MG0150 (11): Virus Core M"], [["Keyword: Hidden Forbidden Holy Ground"]],
                                    only_check_listed=True)


class TestChests(AuraTestBase):
    def test_a_chest_needs_its_keyword(self) -> None:
        chest = "Chest 1: Expansive Haunted Sea of Sand"
        self.assertAccessDependency([chest], [["Keyword: Expansive Haunted Sea of Sand"]], only_check_listed=True)

    def test_the_tutorial_areas_chests_need_nothing(self) -> None:
        self.assertTrue(self.can_reach_location("Chest 1: Bursting Passed Over Aqua Field"))

    def test_a_fixed_chest_item_is_in_the_pool(self) -> None:
        self.assertIn("Chest 4: Bursting Passed Over Aqua Field", LOCATIONS)
        self.assertGreater(len(ITEMS), 38)

    def test_the_remedy_chests_stay(self) -> None:
        self.assertFalse([name for name in LOCATIONS if name.startswith("Chest ") and name.endswith(": Putrid Hot-blooded Scaffold")])
        self.assertFalse([name for name, id in LOCATIONS.items() if 31031000 <= id < 31032000])


class TestQuests(AuraTestBase):
    def test_sanjuros_reward_needs_the_kotetsu_sword(self) -> None:
        # (event 58 checks the player holds it, from Far Thunder's statue, before the reward)
        self.assertIn("Kotetsu Sword", needs(VOL1, "SANJURO (58): Tolerance Book"))
        self.assertEqual(VOL1["items"]["Kotetsu Sword"][1], "progression")
        self.assertNotIn("Kotetsu Sword", needs(VOL1, "SANJURO (58): Keyword: Hideous Destroyer's Far Thunder"))


class TestMembers(AuraTestBase):
    def test_every_address_is_once_in_the_pool(self) -> None:
        for code in MEMBER_CODES:
            names = [n for n, (id, _) in ITEMS.items() if id == 17000 + code + 1]
            self.assertEqual(len(names), 1, code)
        self.assertNotIn(2, MEMBER_CODES)  # Orca's, the tutorial's, stays

    def test_the_story_after_blackrose_joins_needs_her_address(self) -> None:
        self.assertIn("Member Address: BlackRose", GOAL_NEEDS)
        self.assertEqual(VOL1["items"]["Member Address: BlackRose"][1], "progression")
        self.assertAccessDependency(["MG0150 (11): Virus Core M"], [["Member Address: BlackRose"]],
                                    only_check_listed=True)

    def test_her_own_address_needs_nothing(self) -> None:
        self.assertEqual(needs(VOL1, "MG0150 (11): Member Address: BlackRose"), [])


class TestMilestones(AuraTestBase):
    def test_milestones_need_nothing(self) -> None:
        for name in ("Open 5 Chests", "Open 50 Chests", "Open 1 Gott Statue", "Open 12 Gott Statues",
                     "Seal 100 Magic Portals", "Gate to 40 Areas"):
            self.assertEqual(needs(VOL1, name), [], name)
            self.assertTrue(self.can_reach_location(name), name)

    def test_drain_milestones_need_data_drain(self) -> None:
        self.assertAccessDependency(["Data Drain 1 Time", "Data Drain 20 Times"], [["Data Drain"]],
                                    only_check_listed=True)

    def test_milestone_ids(self) -> None:
        self.assertEqual(LOCATIONS["Open 10 Chests"], 32000010)
        self.assertEqual(LOCATIONS["Open 3 Gott Statues"], 33000003)
        self.assertEqual(LOCATIONS["Data Drain 5 Times"], 34000005)
        self.assertEqual(LOCATIONS["Seal 25 Magic Portals"], 35000025)
        self.assertEqual(LOCATIONS["Gate to 10 Areas"], 36000010)


class TestPool(AuraTestBase):
    def test_the_pool_fills_every_location(self) -> None:
        mine = [loc for loc in self.multiworld.get_locations(self.player) if loc.address is not None]
        pool = [item for item in self.multiworld.itempool if item.player == self.player]
        self.assertEqual(len(mine), len(pool))


class TestDataDrain(AuraTestBase):
    def test_the_bracelet_is_mg0150s(self) -> None:
        for name, (drain, _) in VOL1["locations"].items():
            if "(11): " in name:
                self.assertFalse(drain, name)
            elif "(12): " in name or "(30): " in name:
                self.assertTrue(drain, name)

    def test_it_is_once_in_the_pool_as_progression(self) -> None:
        names = [item.name for item in self.multiworld.itempool if item.player == self.player]
        self.assertEqual(names.count("Data Drain"), 1)
        self.assertTrue(self.world.create_item("Data Drain").advancement)

    def test_the_story_after_the_bracelet_needs_it(self) -> None:
        after = [name for name, (drain, _) in VOL1["locations"].items() if drain]
        self.assertTrue(after)
        self.assertAccessDependency(after, [["Data Drain"]], only_check_listed=True)

    def test_the_bracelets_own_event_does_not(self) -> None:
        self.collect_by_name(["Keyword: Hidden Forbidden Holy Ground", "Member Address: BlackRose"])
        self.assertTrue(self.can_reach_location("MG0150 (11): Virus Core M"))


class TestDataDrainOff(AuraTestBase):
    options = {"shuffle_data_drain": False, "progressive_sprint": False, "trap_percentage": 0}

    def test_no_abilities_or_traps(self) -> None:
        names = {item.name for item in self.multiworld.itempool if item.player == self.player}
        self.assertFalse(names & (set(ABILITIES) | set(TRAPS)))

    def test_the_ending_needs_only_the_story(self) -> None:
        self.collect_by_name(GOAL_NEEDS)
        self.assertBeatable(True)

    def test_slot_data_says_so(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["data_drain"], 0)


class TestSprintAndFiller(AuraTestBase):
    def test_two_sprints(self) -> None:
        names = [item.name for item in self.multiworld.itempool if item.player == self.player]
        self.assertEqual(names.count("Progressive Sprint"), 2)

    def test_filler_varies(self) -> None:
        names = {item.name for item in self.multiworld.itempool if item.player == self.player}
        self.assertGreater(len(names & set(FILLERS)), 3)


class TestAllTraps(AuraTestBase):
    options = {"trap_percentage": 100}

    def test_the_filler_is_traps(self) -> None:
        pool = [item for item in self.multiworld.itempool if item.player == self.player]
        traps = [item for item in pool if item.name in TRAPS]
        self.assertGreater(len(traps), 20)
        self.assertFalse([item for item in pool if item.name in FILLERS and item.name not in ITEMS])
        self.assertTrue(all(item.trap for item in traps))



class TestVol1Only(AuraTestBase):
    def test_nothing_of_vol_2(self) -> None:
        self.assertFalse([n for n in VOL1["locations"] if 10000000 <= LOCATIONS[n] < 30000000])
        self.assertEqual(self.world.fill_slot_data()["ending_group"], 31)

    def test_nothing_waits_for_the_last_event(self) -> None:
        # (the ending plays by itself after event 30: SERVER1 (62), which needs it, comes too late)
        self.assertFalse([n for n in VOL1["locations"] if "(62): " in n or n.endswith("Hideous Someone's Giant")])


class TestBothVolumes(AuraTestBase):
    options = {"volumes": "vol_1_and_2"}

    def test_the_goal_is_vol_2s_ending(self) -> None:
        data = self.world.fill_slot_data()
        self.assertEqual((data["ending_group"], data["volume"], data["data_drain"]), (116, 2, 1))
        self.assertEqual(self.multiworld.get_location("Vol. 2 ending", self.player).item.name, "Victory")

    def test_it_holds_both(self) -> None:
        self.assertLessEqual(set(VOL1["locations"]), set(BOTH["locations"]))
        self.assertLessEqual(set(VOL2["locations"]), set(BOTH["locations"]))
        # (Vol. 1's last side quest can be played now)
        self.assertIn("SERVER1 (62): Virus Core T", BOTH["locations"])

    def test_vol_2_needs_vol_1s_story(self) -> None:
        first = needs(BOTH, "M201 (101): BK of Absolute")
        for name in GOAL_NEEDS:
            self.assertIn(name, first)
        self.assertTrue(BOTH["locations"]["SIGN-02 (165): M:Wavemaster"][0])

    def test_the_second_m_gate_needs_a_second_core(self) -> None:
        # (Twin Hills' gate uses the first Virus Core M up)
        self.assertEqual(BOTH["items"]["Virus Core M"][0], 2)
        self.assertEqual(needs(BOTH, "M203 (103): Virus Core P").count("Virus Core M"), 1)
        self.assertEqual(needs(BOTH, "M208 (108): Forestlore").count("Virus Core M"), 2)
        self.collect_by_name([n for n in BOTH["goal_needs"] if n != "Virus Core M"] + ["Data Drain"])
        cores = self.get_items_by_name("Virus Core M")
        self.collect(cores[0])
        self.assertTrue(self.can_reach_location("M203 (103): Virus Core P"))
        self.assertFalse(self.can_reach_location("M208 (108): Forestlore"))
        self.assertBeatable(False)
        self.collect(cores[1])
        self.assertTrue(self.can_reach_location("M208 (108): Forestlore"))
        self.assertBeatable(True)

    def test_a_lambda_statue_waits_for_its_server(self) -> None:
        statue = "Gott Statue: Nameless Seeker's Prairie"
        self.collect_by_name(["Keyword: Nameless Seeker's Prairie"])
        self.assertFalse(self.can_reach_location(statue))
        self.collect_by_name(GOAL_NEEDS + ["Data Drain", "Keyword: Soaring Sky Bounded Abyss"])
        self.assertTrue(self.can_reach_location(statue))


class TestVol2Only(AuraTestBase):
    options = {"volumes": "vol_2"}

    def test_nothing_of_vol_1(self) -> None:
        self.assertFalse([n for n in VOL2["locations"] if LOCATIONS[n] < 10000000])
        self.assertNotIn(15, VOL2["keywords"])
        self.assertNotIn("Member Address: BlackRose", VOL2["items"])

    def test_data_drain_is_not_an_item(self) -> None:
        names = {item.name for item in self.multiworld.itempool if item.player == self.player}
        self.assertNotIn("Data Drain", names)
        self.assertEqual(self.world.fill_slot_data()["data_drain"], 0)
        self.assertTrue(self.can_reach_location("Data Drain 1 Time"))

    def test_the_story_alone_wins(self) -> None:
        self.collect_by_name(VOL2["goal_needs"][1:])
        self.assertBeatable(False)
        self.collect_by_name(VOL2["goal_needs"])
        self.assertBeatable(True)

    def test_quests_that_shuffling_would_stop_stay(self) -> None:
        # (what an event gives, checks and takes back; and the statues whose treasure a quest wants)
        for name in ("Paper Cloak", "Basin Shield", "Mad Opener", "Love Archery", "Demonic Sword"):
            self.assertNotIn(name, ITEMS)
        self.assertNotIn("M213 (113): Spark Sword (E)", LOCATIONS)
        self.assertFalse({30000600, 30000630} & set(LOCATIONS.values()))
        self.assertNotIn(15063, {v[0] for v in ITEMS.values()})  # the Spark Sword the event carries

    def test_nothing_waits_for_the_last_event(self) -> None:
        self.assertFalse([n for st in (VOL2, BOTH) for n in st["locations"] if "(154): " in n or "(163): " in n])

    def test_party_chatter_is_not_a_need(self) -> None:
        # (events 105 and 114 say a line for whoever is there: nobody has to be)
        self.assertFalse([n for n in VOL2["goal_needs"] if n.startswith("Member Address: ")])


class TestVols1To3(AuraTestBase):
    options = {"volumes": "vol_1_to_3"}

    def test_the_goal_is_vol_3s_ending(self) -> None:
        data = self.world.fill_slot_data()
        self.assertEqual((data["ending_group"], data["volume"], data["data_drain"]), (219, 3, 1))
        self.assertEqual(self.multiworld.get_location("Vol. 3 ending", self.player).item.name, "Victory")

    def test_it_holds_all_three(self) -> None:
        for st in (BOTH, VOL3):
            self.assertLessEqual(set(st["locations"]), set(ALL3["locations"]))
        # (Vol. 2's last side quests can be played now)
        self.assertTrue([n for n in ALL3["locations"] if "(154): " in n])

    def test_vol_3_needs_the_story_before_it(self) -> None:
        first = needs(ALL3, "M303 (203): Epitaph 02")
        for name in BOTH["goal_needs"]:
            self.assertIn(name, first)

    def test_the_search_quests_need_the_memory_fragments(self) -> None:
        # (each meeting is after the one before it: a fragment asked for once is needed from then on)
        def fragments(name: str) -> list:
            return [n for n in needs(ALL3, name) if n.startswith("M:")]
        self.assertEqual(fragments("SEARCH BT (268): BT's Wand"), ["M:Wavemaster"])
        self.assertEqual(fragments("SEARCH TUKASA (275): Tsukasa's Wand"),
                         ["M:Heavy Axeman", "M:Long Arm", "M:Twin Blade", "M:Wavemaster"])
        self.assertEqual(ALL3["items"]["M:Wavemaster"], (1, "progression"))


class TestVols2And3(AuraTestBase):
    options = {"volumes": "vol_2_and_3"}

    def test_it_holds_both(self) -> None:
        st = SETS["vol_2_and_3"]
        self.assertLessEqual(set(VOL2["locations"]) | set(VOL3["locations"]), set(st["locations"]))
        self.assertFalse([n for n in st["locations"] if LOCATIONS[n] < 10000000])
        self.assertEqual(self.world.fill_slot_data()["ending_group"], 219)

    def test_data_drain_is_not_an_item(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["data_drain"], 0)


class TestVol3Only(AuraTestBase):
    options = {"volumes": "vol_3"}

    def test_nothing_of_vols_1_and_2(self) -> None:
        self.assertFalse([n for n in VOL3["locations"] if LOCATIONS[n] < 20000000])
        self.assertNotIn("M:Wavemaster", VOL3["items"])
        self.assertEqual(VOL3["members"], [14])  # (Terajima Ryoko: Vol. 3's only new address)

    def test_sigma_waits_for_its_event(self) -> None:
        # (event 203 opens the server, and its own area must be played first)
        sigma = "Keyword: Chatting Snaring Twins"
        self.assertEqual(needs(VOL3, "M303 (203): " + sigma), [])
        for name in ("Gott Statue: Spun Bloody Tragedy", "SIGN-7 (265): Bear's Sword",
                     "SEARCH MIMIRU (267): Healing Elixir"):
            self.assertIn(sigma, needs(VOL3, name))
        self.assertNotIn(sigma, needs(VOL3, "SIGN-6 (264): Sora's Blades"))

    def test_the_story_alone_wins(self) -> None:
        self.collect_by_name(VOL3["goal_needs"][1:])
        self.assertBeatable(False)
        self.collect_by_name(VOL3["goal_needs"])
        self.assertBeatable(True)

    def test_quests_that_shuffling_would_stop_stay(self) -> None:
        # (260's Tonosama Sword and 261's Moon Knife are their areas' statues; 257's are traded on)
        for name in ("Tonosama Sword", "Moon Knife", "Red Sword", "Blue Boots", "Yellow Cap"):
            self.assertNotIn(name, ITEMS)
        self.assertFalse({30000880, 30000890} & set(LOCATIONS.values()))

    def test_nothing_waits_for_the_last_event(self) -> None:
        for st in (ALL3, SETS["vol_2_and_3"], VOL3):
            self.assertFalse([n for n in st["locations"] if "(254): " in n or "(263): " in n])

    def test_grunty_foods_are_filler(self) -> None:
        self.assertEqual(VOL3["items"]["Golden Egg"], (1, "filler"))


class TestVols1To4(AuraTestBase):
    options = {"volumes": "vol_1_to_4"}

    def test_the_goal_is_vol_4s_ending(self) -> None:
        data = self.world.fill_slot_data()
        self.assertEqual((data["ending_group"], data["volume"], data["data_drain"]), (314, 4, 1))
        self.assertEqual(self.multiworld.get_location("Vol. 4 ending", self.player).item.name, "Victory")

    def test_it_holds_all_four(self) -> None:
        for st in (ALL3, SETS["vol_2_to_4"], SETS["vol_3_and_4"], VOL4):
            self.assertLessEqual(set(st["locations"]), set(ALL4["locations"]))
        # (Vol. 3's last side quests can be played now)
        self.assertTrue([n for n in ALL4["locations"] if "(254): " in n])

    def test_vol_4_needs_the_story_before_it(self) -> None:
        first = needs(ALL4, "M401 (301): Keyword: Bigoted Snowflake's Capsule")
        for name in ALL3["goal_needs"]:
            self.assertIn(name, first)

    def test_everything_in_vol_4_needs_data_drain(self) -> None:
        # (its portals hold Data Bugs, which only a Data Drain ends)
        milestone = lambda n: 32000000 <= LOCATIONS[n] < 40000000
        self.assertFalse([n for n in VOL4["locations"] if not milestone(n) and not ALL4["locations"][n][0]])


class TestVols2To4(AuraTestBase):
    options = {"volumes": "vol_2_to_4"}


class TestVols3And4(AuraTestBase):
    options = {"volumes": "vol_3_and_4"}


class TestVol4Only(AuraTestBase):
    options = {"volumes": "vol_4"}

    def test_its_ids_are_past_the_others(self) -> None:
        for name, id in LOCATIONS.items():
            if "): " in name and not name.startswith(("Chest ", "Gott Statue: ")):
                group = int(name.split("): ")[0].rsplit("(", 1)[1])
                self.assertEqual(id // 100000, group + (100 if group >= 300 else 0), name)
        self.assertFalse([n for n in VOL4["locations"] if LOCATIONS[n] < 30000000])
        self.assertEqual(LOCATIONS["M404 (304): Epitaph 04"], 40415047)

    def test_the_story_alone_wins(self) -> None:
        self.collect_by_name(VOL4["goal_needs"][1:])
        self.assertBeatable(False)
        self.collect_by_name(VOL4["goal_needs"])
        self.assertBeatable(True)

    def test_the_altar_waits_for_the_four_data_bugs(self) -> None:
        # (its gate takes Virus Cores W to Z, which only they drop)
        chest = needs(VOL4, "Chest 1: Reincarnated Purgatorial Altar")
        for area in ("Splendid Emerald Nobleman", "Dreaming Moonlit Gravestone", "Muted Starving Dry Sea",
                     "Rotting Countless Sacrifice"):
            self.assertIn("Keyword: " + area, chest)

    def test_nothing_after_the_ending(self) -> None:
        self.assertFalse([n for n in LOCATIONS if any(f"({g}): " in n for g in (315, 316, 317, 354, 360))])

    def test_what_a_player_may_not_get_stays(self) -> None:
        # (359: the highest friendship with two members, and one of two items; 355's Marine Spear is its area's statue)
        self.assertFalse([n for n in LOCATIONS if "(359): " in n or "Raging Facing Mirrors Virgin" in n])
        for name in ("The Sun Fang", "Subaru's Axe", "Marine Spear", "Keyword: Raging Facing Mirrors Virgin"):
            self.assertNotIn(name, ITEMS)


class TestGatesThatWaitForMembers(AuraTestBase):
    options = {"volumes": "vol_1_to_4"}

    def test_statues_and_chests_need_the_member(self) -> None:
        for place, member in (("Gott Statue: Putrid Hot-blooded Scaffold", "Piros"),
                              ("Chest 1: Bottomless Guffawing Raw Ore", "Moonstone"),
                              ("Gott Statue: Generous Bemused Virgin", "Terajima Ryoko"),
                              ("Chest 1: Breezing Sage's Walkway", "Moonstone"),
                              ("Chest 1: Collapsed Traveler's Fort", "Marlo"),
                              ("Chest 1: Nameless Pseudo Sea of Sand", "Rachel")):
            self.assertIn(f"Member Address: {member}", needs(ALL4, place), place)
        self.assertIn("Member Address: Piros", needs(VOL1, "Gott Statue: Putrid Hot-blooded Scaffold"))
