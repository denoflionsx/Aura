from . import AuraTestBase
from ..data import GOAL_NEEDS, LOCATIONS


class TestVirusCores(AuraTestBase):
    def test_story_after_the_first_protected_area_needs_virus_core_m(self) -> None:
        after = [name for name, (_, _, needs) in LOCATIONS.items() if "Virus Core M" in needs]
        self.assertTrue(after)
        self.assertAccessDependency(after, [["Virus Core M"]], only_check_listed=True)

    def test_events_before_any_gate_need_nothing(self) -> None:
        free = [name for name, (_, _, needs) in LOCATIONS.items() if not needs]
        self.assertTrue(free)
        for name in free:
            self.assertTrue(self.can_reach_location(name), name)

    def test_the_ending_needs_the_story_cores(self) -> None:
        self.assertEqual(sorted(GOAL_NEEDS), ["Virus Core M", "Virus Core O"])
        self.assertBeatable(False)
        self.collect_by_name(GOAL_NEEDS)
        self.assertBeatable(True)
