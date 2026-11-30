"""Geometry regressions runnable without the editor: python Tools/tests/test_regional_environment.py"""
import math
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from biome_layout import Clearances, Cover, Surface
from generate_world import generate
from regional_relief import cascades, write_relief
from watershed import watershed


class RegionalEnvironment(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.plan, height = generate(1729)
        cls.original = staticmethod(height)
        cls.clear = Clearances(cls.plan)
        cls.work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.work.cleanup)
        delta = Path(cls.work.name)/"relief.r16"
        write_relief(delta, cls.plan, cls.clear)
        cls.relief = Surface(delta, cls.plan)

    def test_water_covers_basins_even_with_a_deep_hole_at_the_centre(self):
        centres = {tuple(lake["xy_m"]) for lake in self.plan["lakes"]}
        def bed(x,y):
            return -30. if (x,y) in centres else 0.
        lakes,_ = watershed(self.plan, bed)
        self.assertEqual(len(lakes), 7)
        for lake in lakes:
            self.assertGreater(lake["z"], 0, lake["id"])
            pts = lake["points"]
            # Reverse map Y just as the Unreal bake does.
            area = sum(b[0]*a[1]-a[0]*b[1] for a,b in zip(pts,pts[1:]+pts[:1]))/2
            self.assertGreater(area, .9*math.pi*math.prod(lake["radii"]), lake["id"])

    def test_waterfall_grade_and_route_clearance(self):
        for fall in cascades(self.plan):
            def surface(offset):
                x,y = fall["x"]+offset*fall["dx"],fall["y"]+offset*fall["dy"]
                return self.original(x,y)+self.relief(x,y)
            self.assertGreater(surface(-5)-surface(6), 4., fall["id"])
        for route in self.plan["m4_route"]:
            for segment in route["segments"]:
                self.assertAlmostEqual(self.relief(*segment["start"][:2]),0,delta=.1)

    def test_habitat_mask_uses_world_y_and_excludes_reserved_land(self):
        size = 128
        out = Path(self.work.name)/"biomes.png"
        data = Cover(self.plan).write_mask(out,self.plan,self.relief,self.clear,size=size)
        self.assertEqual(len(data), size*size*3)
        self.assertGreater(max(data[::3]), 240)
        width,depth = self.plan["size_m"]
        for j in range(size):
            for i in range(size):
                if not self.clear.allows(width*(i+.5)/size,depth*(1-(j+.5)/size)):
                    start = 3*(size*j+i)
                    self.assertEqual(data[start:start+3],bytes(3))


if __name__ == "__main__":
    unittest.main()
