# Math.cbrt answers what CRuby does on every libc: glibc's cbrt is off by an
# ulp on an exact cube (cbrt(27.0) is 3.0000000000000004 there), which CRuby
# refines with one Newton step. A Math held in a value hands its call to the
# constant's, so it answers the same.
p Math.cbrt(27.0)
p Math.cbrt(8.0)
p Math.cbrt(-27.0)
p Math.cbrt(1000.0)
p Math.cbrt(64)
p Math.cbrt(0.0)
p Math.cbrt(-0.0)
p Math.cbrt(Float::INFINITY)
p Math.cbrt(-Float::INFINITY)
p Math.cbrt(Float::NAN).nan?
p [Math, 1][0].cbrt(27.0)
def id(v) = v
p id(Math).cbrt(125.0)
