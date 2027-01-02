# Kernel#Complex of a builtin value that is no number (a Symbol, an Array, a
# Regexp ...) raises TypeError, or answers nil with exception: false, also
# where the program gives some other class a to_c.
class Point
  def initialize(x) = @x = x
  def to_c = Complex(@x, 1)
end

def show
  r = begin
    yield
  rescue TypeError => e
    "#{e.class}: #{e.message}"
  end
  p r
end

show { Complex(:a) }
show { Complex([1]) }
show { Complex({a: 1}) }
show { Complex(1..2) }
show { Complex(/re/) }
show { Complex(1, :b) }
show { Complex(:a, 1) }
show { Complex(:a, exception: false) }
show { Complex([1], exception: false) }
show { Complex(:a, exception: true) }
def sym = :z
show { Complex(sym) }
[:p, :q].each { |s| show { Complex(s) } }

# numbers, Strings and the program's own to_c are as before
show { Complex(Point.new(4)) }
show { Complex(2, 3) }
show { Complex(1.5) }
show { Complex("3+4i") }
show { Complex(2r) }
show { Complex(nil) }
