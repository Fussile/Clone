"""Regression checks for shell-only landmarks and downtown lots."""
import math
from pathlib import Path
import sys
import struct
import tempfile
import unittest
from collections import defaultdict

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import civic_landmarks
from downtown_layout import align_city_foundations, stamp_city


class ShellBake(unittest.TestCase):
    def setUp(self):
        self.calls = defaultdict(list)

    def capture(self, kind):
        def emit(*args, **kwargs):
            self.calls[kind].append((args,kwargs))
            return True
        return emit

    def test_campus_keeps_exterior_leaves_and_true_breach_openings(self):
        civic_landmarks.campus("campus",0,0,0,
            *(self.capture(k) for k in ("box","door","cache","encounter","sign","art","wreck")),
            defaultdict(str))
        self.assertEqual(len(self.calls["art"]),5)
        self.assertEqual(len(self.calls["door"]),10)
        self.assertFalse(self.calls["cache"] or self.calls["encounter"])
        self.assertTrue(all(a[6]==2.2 for a,_ in self.calls["door"]))
        for art,_ in self.calls["art"]:
            key,_,x,y,_,w,d,_,_,yaw,opening=art
            right = next(args for args,_ in self.calls["box"] if args[0]==key+"_front_1")
            # Last 3 m in local +X are free all the way through the ground wall.
            u=(right[2]-x)*math.cos(math.radians(yaw))-(right[3]-y)*math.sin(math.radians(yaw))
            self.assertAlmostEqual(u+right[5]/2,w/2-3.)
            self.assertAlmostEqual(u-right[5]/2,opening/2)

    def test_tower_cores_connect_to_real_floors_and_respect_authored_layouts(self):
        lots = [dict(id="lot"+str(n),x=n*60,y=0,z=0,w=23,d=20,yaw=0,
                     base=-.3,road_z=0,setback=3.2,facade="OfficeFacade",levels=n) for n in (5,9,13,25)]
        stamp_city(lots,[],*(self.capture(k) for k in
            ("box","facade","prop","door","cache","furnishing","tower","church","ladder")),
            defaultdict(str),self.capture("home"),self.capture("access"),lambda key,*_: "lot25_" in key)
        self.assertEqual(len(self.calls["facade"]),4)
        self.assertEqual(sum(a[0].endswith("_foyer_door") for a,_ in self.calls["door"]),4)
        self.assertEqual(sum("_escape_exit_" in a[0] for a,_ in self.calls["door"]),5+9+13)
        self.assertEqual(len(self.calls["tower"]),3)
        self.assertEqual(len(self.calls["cache"]),3)
        self.assertEqual(len(self.calls["access"]),6)
        for levels,(args,_) in zip((5,9,13),self.calls["tower"],strict=True):
            _,_,_,_,_,_,parts=args
            self.assertTrue(all(min(size)>0 for _,_,size,_,_ in parts))
            self.assertTrue(any(mesh=="DiningChair" for mesh,*_ in parts))
            treads=[pos[2]+size[2]/2 for mesh,pos,size,_,_ in parts if mesh=="HelicalTread"]
            self.assertEqual(len(treads),levels*2+(levels-1)*22)
            self.assertEqual(len({round(z,4) for z in treads}),1+(levels-1)*22)
            for rise,top in enumerate(sorted({round(z,4) for z in treads})):
                self.assertAlmostEqual(top,rise*3.65/22,places=3)
            self.assertFalse(any(mesh=="slab" and pitch for mesh,_,_,pitch,_ in parts))
        self.assertTrue(all(args[9]==3.65 for args,_ in self.calls["facade"]))

    def test_fire_landing_uses_imported_terrain_and_steep_lobbies_get_steps(self):
        pixels = [32768]*(41*41)
        pixels[(40-26)*41+20] += 128
        lot = dict(id="infill",x=20,y=20,z=.1,w=23,d=9,yaw=0,base=-.25,road_z=0,
                   setback=3.2,facade="OfficeFacade",levels=3)
        with tempfile.TemporaryDirectory() as directory:
            raw = Path(directory)/"terrain.r16"
            raw.write_bytes(struct.pack("<1681H",*pixels))
            grounded, = align_city_foundations([lot],raw,(40,40))
        self.assertAlmostEqual(grounded["z"],1.08)
        self.assertEqual(lot["z"],.1)
        stamp_city([grounded],[],*(self.capture(k) for k in
            ("box","facade","prop","door","cache","furnishing","tower","church","ladder")),
            defaultdict(str),self.capture("home"),self.capture("access"))
        treads = [args for args,_ in self.calls["box"] if "_approach_step_" in args[0]]
        self.assertGreater(len(treads),1)
        tops = [grounded["z"]]+[args[4]+args[7] for args in treads]
        self.assertAlmostEqual(tops[-1],grounded["road_z"])
        self.assertTrue(all(0 < high-low <= .171 for high,low in zip(tops,tops[1:])))

    def test_homes_have_real_entrances_and_furnished_rooms(self):
        from building_plans import residence
        for style in ("Villa","TimberStone","European"):
            for seed in range(12):
                home,entry,half_depth=residence(style,str(seed))
                self.assertIn(("entry",entry,-half_depth,0),home.doors)
                self.assertEqual(len({door[0] for door in home.doors}),len(home.doors))
                self.assertTrue({"Range","Hob","Loaf","Mug","SodaBottle","Wardrobe","DiningChair"} <=
                                {part[0] for part in home.parts})
                self.assertTrue(all(min(size)>0 for _,_,size,_,_ in home.parts))


if __name__=="__main__":
    unittest.main()
