"""Regression checks for shell-only landmarks and downtown lots."""
import math
from pathlib import Path
import sys
import unittest
from collections import defaultdict

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import civic_landmarks
from downtown_layout import stamp_city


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

    def test_towers_do_not_stamp_suites_or_interior_instances(self):
        lots = [dict(id="lot"+str(n),x=n*60,y=0,z=0,w=23,d=20,yaw=0,
                     base=-.3,road_z=0,setback=3.2,facade="OfficeFacade",levels=n) for n in (5,9,13,25)]
        stamp_city(lots,[],*(self.capture(k) for k in
            ("box","facade","prop","door","cache","furnishing","tower","church","ladder")),
            defaultdict(str),self.capture("home"))
        self.assertEqual(len(self.calls["facade"]),4)
        self.assertEqual(len(self.calls["door"]),4)
        self.assertFalse(self.calls["tower"] or self.calls["cache"] or self.calls["furnishing"])
        self.assertTrue(all(args[9]==3.65 for args,_ in self.calls["facade"]))

if __name__=="__main__":
    unittest.main()
