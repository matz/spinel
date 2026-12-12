# A String assigned through a multiple assignment's two-index target into a general or
# numeric Array is spliced as the handle it is held as (a literal, a local, a method's
# answer); the Array holds that String itself, so a later change of the local is seen
# through it.
pa = [1, "x"]
pa[0, 1], u = "lit", 2
p pa, u
pb = [1, "x"]
pb[0, 1], v = pb[1], 3
p pb, v
def m1 = +"m1"
s = +"loc"
pa[0, 1], u = s, 2
s << "!"
p pa, u
pa[1, 2], w = m1, 3
p pa, w
fa = [1.5, 2.5]
fa[0, 1], q = "f", 5
p fa, q
ia = [1, 2, 3]
ia[1, 1], r = "i", 6
p ia, r
pa[0, 1], pa[1, 1] = "a", "b"
p pa
