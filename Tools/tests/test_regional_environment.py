"""Geometry regressions runnable without the editor: python Tools/tests/test_regional_environment.py"""
import math
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from biome_layout import Clearances, Cover, Surface, scatter, stand_spacing
from meadow_turf import blades
from types import SimpleNamespace
import struct
import zlib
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

    def test_crowns_form_cover_and_leave_gaps_in_a_stocked_stand(self):
        diameters = {"Spruce":6., "Alder":10.}
        names = list(diameters)
        spacing,scales = stand_spacing(diameters,{"Spruce":17., "Alder":18.})
        cover = SimpleNamespace(weights=lambda x,y,z:(0.,1.,0.,0.))
        clear = SimpleNamespace(allows=lambda x,y:True)
        batches = scatter({"seed":1729,"size_m":[220,220]},lambda x,y:0.,cover,clear,
                          names,names,["Sapling"],spacing,scales,["Fern"])
        crowns = [(x,y,(diameters[n]*scale/2)**2) for (_,_,n),batch in batches.items()
                  if n in diameters for x,y,_,_,scale in batch]
        covered = [any((x-cx)**2+(y-cy)**2 < radius2 for cx,cy,radius2 in crowns)
                   for x in range(10,210,2) for y in range(10,210,2)]
        self.assertGreater(sum(covered)/len(covered),.74)
        self.assertLess(sum(covered)/len(covered),.94)

    def test_sward_roots_fill_each_cell_at_both_detail_levels(self):
        for detailed,extent,bins in ((True,75,8),(False,150,9)):
            vertices,uvs,indices = blades(detailed)
            self.assertEqual(len(vertices),len(uvs))
            self.assertEqual(len(indices)%3,0)
            self.assertTrue(all(0<=i<len(vertices) for i in indices))
            root_bins=set()
            stride = 6 if detailed else 3
            for i in range(0,len(vertices),stride):
                left,right=vertices[i:i+2]
                self.assertEqual(uvs[i][1],0)
                self.assertEqual(uvs[i+stride-1][1],1)
                x,y=((left[k]+right[k])/2 for k in (0,1))
                root_bins.add((int((.5+x/extent)*bins),int((.5+y/extent)*bins)))
            self.assertEqual(root_bins,{(x,y) for x in range(bins) for y in range(bins)})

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
        habitat = Path(self.work.name)/"habitat.png"
        data = Cover(self.plan).write_mask(out,self.plan,self.relief,self.clear,size=size,habitat_path=habitat)
        png = habitat.read_bytes()
        start = png.index(b"IDAT")
        n = struct.unpack(">I",png[start-4:start])[0]
        scanlines = zlib.decompress(png[start+4:start+4+n])
        self.assertEqual(scanlines,b"".join(bytes(1)+data[i:i+3*size] for i in range(0,len(data),3*size)))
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
