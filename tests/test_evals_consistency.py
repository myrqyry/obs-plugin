"""Consistency checks for skills/EVALS.md evaluation cases.

EVALS.md is authored candidate material: structure and inheritance are
tested, independent agent selection/behavioral evaluation is still
pending. This test guarantees the cases stay machine-checkable — every
row names a real repository-local skill, and every repository-local
skill is covered by at least one case. It does not run agents.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKILLS_DIR = ROOT / "skills"
EVALS = SKILLS_DIR / "EVALS.md"
# skills/EVALS.md is template-only guidance: the generator copies portable
# SKILL.md files but not EVALS.md, so this suite skips cleanly in generated
# projects instead of failing on the missing file.
needs_evals = unittest.skipUnless(
    EVALS.exists(),
    "skills/EVALS.md is template-only and absent in generated projects",
)


def local_skill_names() -> set[str]:
    return {p.parent.name for p in SKILLS_DIR.glob("*/SKILL.md")}


def eval_rows() -> list[tuple[str, str]]:
    text = EVALS.read_text(encoding="utf-8")
    rows = []
    for line in text.splitlines():
        if not line.startswith("|") or line.startswith("| ---") or "Task |" in line:
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) >= 2:
            rows.append((cells[0], cells[1]))
    return rows


def named_skills(route: str) -> set[str]:
    return set(re.findall(r"obs-[a-z0-9-]+", route))


@needs_evals
class EvalsConsistency(unittest.TestCase):
    def test_every_row_names_a_real_skill_or_none_route(self):
        known = local_skill_names()
        rows = eval_rows()
        self.assertGreater(len(rows), 0, "EVALS.md must contain evaluation rows")
        for task, route in rows:
            named = named_skills(route)
            unknown = named - known
            self.assertFalse(unknown, f"EVALS row '{task}' names unknown skills: {sorted(unknown)}")
            if not named:
                self.assertIn("none", route.lower(),
                              f"EVALS row '{task}' names no skill and is not a none-route")

    def test_every_local_skill_is_covered(self):
        covered: set[str] = set()
        for _task, route in eval_rows():
            covered |= named_skills(route)
        missing = local_skill_names() - covered
        self.assertFalse(missing, f"skills with no EVALS case: {sorted(missing)}")

    def test_evals_status_is_not_claimed_as_passing(self):
        text = (SKILLS_DIR / "EVALS.md").read_text(encoding="utf-8")
        self.assertIn("pending", text,
                      "EVALS.md must state independent evaluation is pending until it actually runs")


if __name__ == "__main__":
    unittest.main()
