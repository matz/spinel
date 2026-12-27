# sleep checks its interval as CRuby does: a negative one, NaN, an infinite one and one past the time range raise
def t
  yield
rescue => e
  p e.class, e.message
end
t { sleep(Float::NAN) }
t { sleep(-Float::INFINITY) }
t { p sleep(-0.0) }
t { p Kernel.sleep(-3) }
t { sleep(-1r) }
t { sleep(-(2**70)) }
t { sleep(2**70) }
t { sleep(Float::INFINITY) }
t { sleep(1e30) }
b = [-1, 2**70, Float::NAN, "x"]
t { sleep(b[0]) }
t { sleep(b[1]) }
t { sleep(b[2]) }
t { sleep(b[3]) }
t { sleep(*b) }
x = -1
t { p sleep(-1) }
t { p sleep(x) }
t { p sleep(-0.5) }
a = [-1]
t { p sleep(a[0]) }
t { p sleep(*a) }
c = [-0.5, "x"]
t { p sleep(c[0]) }
t { p sleep(c[1]) }
