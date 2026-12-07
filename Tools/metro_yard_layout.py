"""Rail geometry in metres along and across each terminal throat."""
import math


def curve(a,b,c,d,steps=18):
    return [tuple((1-t)**3*a[k]+3*(1-t)**2*t*b[k]+3*(1-t)*t*t*c[k]+t**3*d[k]
                  for k in (0,1)) for t in (i/steps for i in range(steps+1))]


def yard_routes():
    depart=curve((30,0),(49,0),(52,-22),(72,-22))
    arc=[(72+22*math.cos(t),22*math.sin(t)) for t in
         (-math.pi/2+i*math.pi/36 for i in range(1,37))]
    arrival=curve((72,22),(52,22),(49,0),(30,0))
    siding=curve((44,0),(53,0),(61,6),(70,6))
    return [[(0,0),(30,0)], depart+arc+arrival[1:], [(30,0),(89,0)], siding+[(89,6)]]
