# A boxed index that can hold a Range takes a slice on an object array the
# program grows with unshift, insert, << or []=: the read answers an Array,
# not an element, so the array stays boxed and each read prints the slice.
class Pt
  attr_reader :x
  def initialize(x); @x = x; end
end

def show(r)
  r.is_a?(Array) ? r.map(&:x) : r.x
end

k = ARGV.size
t = [Pt.new(1)]
t.unshift(Pt.new(2))
i = k > 0 ? 0 : (0..0)
p show(t[i])

u = [Pt.new(5), Pt.new(6)]
u.insert(1, Pt.new(7))
j = k > 0 ? 1 : (1..2)
p show(u[j])

v = [Pt.new(8)]
v << Pt.new(9)
m = k > 0 ? 0 : (0...2)
p show(v[m])

w = [Pt.new(3)]
w[0] = Pt.new(4)
n = k > 0 ? 0 : (0..0)
p show(w[n])

# a table of Float rows grown with unshift, read through a boxed index
rows = [[1.5], [2.5]]
rows.unshift([0.5])
q = k > 0 ? 1 : (1..2)
p rows[q]

# the same through an ivar read before the unshift: an element, or a slice
class Cols
  def initialize
    @cols = [[1.5], [2.5]]
  end

  def go(k)
    r = k > 0 ? 1 : (0..1)
    s = @cols[r]
    @cols.unshift([3.5])
    p s, @cols
  end
end
Cols.new.go(1)
Cols.new.go(0)
