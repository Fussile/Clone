import math
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from factory_layout import HALL, YARD, works_plan


class FactoryLayoutTests(unittest.TestCase):
    def test_staff_and_freight_doors_are_clear_of_fixed_machinery(self):
        for west in (True,False):
            works=works_plan(west)
            doors={tag:(x,y) for tag,x,y,*_ in works.doors}
            self.assertEqual(len(doors),len(works.doors))
            self.assertEqual(doors["receiving"],(-HALL[0]/2,8))
            self.assertEqual(doors["dispatch"],(HALL[0]/2,8))
            for mesh,(x,y,z),(w,d,h),pitch,yaw in works.parts:
                if mesh not in {"steel","SM_WaterTank"} or z-h/2>=2 or z+h/2<.2: continue
                # Project even rotated structural pieces onto the ground plane.
                angle=math.radians(yaw)
                rx=(abs(math.cos(angle))*w+abs(math.sin(angle))*d)/2
                ry=(abs(math.sin(angle))*w+abs(math.cos(angle))*d)/2
                for tag,(px,py) in doors.items():
                    self.assertFalse(abs(px-x)<rx+.34 and abs(py-y)<ry+.34,(west,tag,mesh))

    def test_parcels_contain_distinct_production_lines_and_staff_parking(self):
        for west in (True,False):
            works=works_plan(west)
            meshes=[p[0] for p in works.parts]
            self.assertIn("SM_Industrial_HydraulicPress_01" if west else "SM_Industrial_PumpMotorSkid_01",meshes)
            self.assertNotIn("SM_Industrial_PumpMotorSkid_01" if west else "SM_Industrial_HydraulicPress_01",meshes)
            self.assertGreaterEqual(sum(name.startswith("SM_ShippingContainer") for name in meshes),8)
            self.assertGreaterEqual(len(works.vehicles),12)
            for _,x,y,*_ in works.vehicles:
                self.assertLess(abs(x)+2.5,YARD[0]/2)
                self.assertLess(abs(y)+2.5,YARD[1]/2)
                self.assertLess(y,-12)
