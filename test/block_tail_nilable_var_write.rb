# spinel: int64
# A block whose last expression writes a number to a variable that can be
# nil (a global or a local that starts as nil) answers the number. The
# statement form's value was the variable's nilable slot, and the C did not
# build where the yield's value went into an Integer.

def y2 = [yield(1), yield(2)]
def y1 = yield(1)

p(y2 { |q| d = !d; $g = (d ? 0 : q) })
p $g
p(y2 { |q| $h = q })
p(y1 { |q| $h = q * 10 })
p $h

x = nil
p(y2 { |q| x = q + 1 })
p x

def show
  p yield
rescue ArgumentError => e
  p e.class
end
show { $p = (2.pow(-(2**63))) }
show { $p = 2.pow(3) }
p $p
