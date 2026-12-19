# A block whose last statement writes a global answers the value written.
def show
  p yield
rescue => e
  p e.class
end

show { $g = 5 }
show { $h = 2 ** 3 }
p $h
show { $k = (2.pow(-(2**63))) }
show { $k = 2.pow(-2) }
p $k

def keep
  x = yield
  p x
end
keep { $m = 7 }
keep { $s = "str" }

pr = proc { $n = 11 }
p pr.call
def w = ($q = 12)
p w
