from . import AuraTestBase
from .. import ABILITIES, TRAPS
from ..data import DRAIN_EVENT, DRAIN_GROUPS, ENDING_GROUP, FILLERS, GOAL_NEEDS, ITEMS, KEYWORD_CODES, LOCATIONS, MEMBER_CODES


class TestVirusCores(AuraTestBase):
    def test_story_after_the_first_protected_area_needs_virus_core_m(self) -> None:
        after = [name for name, (_, _, needs) in LOCATIONS.items() if "Virus Core M" in needs]
        self.assertTrue(after)
        self.assertAccessDependency(after, [["Virus Core M"]], only_check_listed=True)

    def test_events_before_any_gate_need_nothing(self) -> None:
        free = [name for name, (id, group, needs) in LOCATIONS.items()
                if not needs and group not in DRAIN_GROUPS and not 34000000 <= id < 35000000]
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
        self.assertFalse([name for name, (id, _, _) in LOCATIONS.items() if 31031000 <= id < 31032000])


class TestQuests(AuraTestBase):
    def test_sanjuros_reward_needs_the_kotetsu_sword(self) -> None:
        # (event 58 checks the player holds it, from Far Thunder's statue, before the reward)
        self.assertIn("Kotetsu Sword", LOCATIONS["SANJURO (58): Tolerance Book"][2])
        self.assertEqual(ITEMS["Kotetsu Sword"][3], "progression")
        self.assertNotIn("Kotetsu Sword", LOCATIONS["SANJURO (58): Keyword: Hideous Destroyer's Far Thunder"][2])


class TestMembers(AuraTestBase):
    def test_every_address_is_once_in_the_pool(self) -> None:
        for code in MEMBER_CODES:
            names = [n for n, (id, _, _, _) in ITEMS.items() if id == 17000 + code + 1]
            self.assertEqual(len(names), 1, code)
        self.assertNotIn(2, MEMBER_CODES)  # Orca's, the tutorial's, stays

    def test_the_story_after_blackrose_joins_needs_her_address(self) -> None:
        self.assertIn("Member Address: BlackRose", GOAL_NEEDS)
        self.assertEqual(ITEMS["Member Address: BlackRose"][3], "progression")
        self.assertAccessDependency(["MG0150 (11): Virus Core M"], [["Member Address: BlackRose"]],
                                    only_check_listed=True)

    def test_her_own_address_needs_nothing(self) -> None:
        self.assertEqual(LOCATIONS["MG0150 (11): Member Address: BlackRose"][2], [])


class TestMilestones(AuraTestBase):
    def test_milestones_need_nothing(self) -> None:
        for name in ("Open 5 Chests", "Open 50 Chests", "Open 1 Gott Statue", "Open 12 Gott Statues",
                     "Seal 100 Magic Portals", "Gate to 40 Areas"):
            self.assertEqual(LOCATIONS[name][2], [], name)
            self.assertTrue(self.can_reach_location(name), name)

    def test_drain_milestones_need_data_drain(self) -> None:
        self.assertAccessDependency(["Data Drain 1 Time", "Data Drain 20 Times"], [["Data Drain"]],
                                    only_check_listed=True)

    def test_milestone_ids(self) -> None:
        self.assertEqual(LOCATIONS["Open 10 Chests"][0], 32000010)
        self.assertEqual(LOCATIONS["Open 3 Gott Statues"][0], 33000003)
        self.assertEqual(LOCATIONS["Data Drain 5 Times"][0], 34000005)
        self.assertEqual(LOCATIONS["Seal 25 Magic Portals"][0], 35000025)
        self.assertEqual(LOCATIONS["Gate to 10 Areas"][0], 36000010)


class TestPool(AuraTestBase):
    def test_the_pool_fills_every_location(self) -> None:
        mine = [loc for loc in self.multiworld.get_locations(self.player) if loc.address is not None]
        pool = [item for item in self.multiworld.itempool if item.player == self.player]
        self.assertEqual(len(mine), len(pool))


class TestDataDrain(AuraTestBase):
    def test_the_bracelet_is_mg0150s(self) -> None:
        self.assertEqual(DRAIN_EVENT, 11)
        self.assertIn(ENDING_GROUP, DRAIN_GROUPS)
        self.assertNotIn(11, DRAIN_GROUPS)

    def test_it_is_once_in_the_pool_as_progression(self) -> None:
        names = [item.name for item in self.multiworld.itempool if item.player == self.player]
        self.assertEqual(names.count("Data Drain"), 1)
        self.assertTrue(self.world.create_item("Data Drain").advancement)

    def test_the_story_after_the_bracelet_needs_it(self) -> None:
        after = [name for name, (_, group, _) in LOCATIONS.items() if group in DRAIN_GROUPS]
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

