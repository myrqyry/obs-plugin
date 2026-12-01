"""Verify covering-array guarantees independently of OBS/SDK availability."""
import itertools
import unittest

from test_feature_matrix import plan_configurations


class MatrixPlan(unittest.TestCase):
    def test_pairwise_covers_every_binary_pair_with_anchors(self):
        for n in (0, 1, 2, 9, 16, 40):
            with self.subTest(features=n):
                names = tuple(f"f{i:02}" for i in range(n))
                rows = tuple(plan_configurations(names, "pairwise"))
                self.assertEqual(rows, tuple(plan_configurations(names, "pairwise")))
                self.assertEqual(len(rows), len(set(rows)))
                self.assertLessEqual(len(rows), 2 * n + 2)
                self.assertIn((), rows)
                self.assertIn(names, rows)
                for feature in names:
                    self.assertIn((feature,), rows)
                    self.assertIn(tuple(f for f in names if f != feature), rows)
                for a, b in itertools.combinations(names, 2):
                    self.assertEqual({(a in r, b in r) for r in rows},
                                     set(itertools.product((False, True), repeat=2)))

    def test_exhaustive_and_focus_are_explicit(self):
        names = ("a", "b", "c", "d")
        self.assertEqual(len(tuple(plan_configurations(names, "all"))), 16)
        rows = tuple(plan_configurations(names, "b"))
        self.assertIn(("b", "c"), rows)
        self.assertIn(("a", "b"), rows)
        self.assertIn(("b", "d"), rows)
        self.assertEqual(tuple(plan_configurations(names, "")),
                         tuple(plan_configurations(names, "pairwise")))
        with self.assertRaises(ValueError):
            tuple(plan_configurations(names, "missing"))


if __name__ == "__main__":
    unittest.main()
