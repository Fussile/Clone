"""The entire raider territory must fit outside protected POIs, including on a rebake."""
import math
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from biome_layout import Clearances
from faction_sites import HAZARDS, layouts
from generate_world import generate


class Settlements(unittest.TestCase):
    def test_settlements_and_patrol_territories(self):
        for seed in (1729, 37):
            plan, height = generate(seed)
            sites = layouts(plan, height)
            self.assertEqual(sites, layouts(plan, height))
            shops = [s for s in sites if s[0] < 6]
            bases = [s for s in sites if s[0] >= 6 and not s[-1]]
            patrols = [s for s in sites if s[-1]]
            self.assertEqual([s[0] for s in shops], list(range(6)))
            self.assertEqual([s[0] for s in bases], [6,7,8])
            self.assertEqual([s[0] for s in patrols], [6,7,8])
            clear = Clearances(plan)
            for _, _, x, y, _ in sites:
                self.assertTrue(all(clear.allows(x+dx,y+dy) for dx in (-9,0,9) for dy in (-8,0,8)))
            cx, cy = plan["downtown_xy_m"]
            by_id = {s["id"]: s for s in plan["sites"]}
            for _, _, x, y, _ in bases + patrols:
                self.assertGreater(math.hypot(max(abs(x-cx)-880,0),max(abs(y-cy)-740,0)),65)
                for key in HAZARDS:
                    sx, sy = by_id[key]["plot_xy_m"]
                    w, d = by_id[key]["footprint_m"]
                    self.assertGreater(math.hypot(max(abs(x-sx)-w/2,0),max(abs(y-sy)-d/2,0)),185)
                self.assertTrue(all(math.hypot(x-tx,y-ty)>215 for _,_,tx,ty,_ in shops))
