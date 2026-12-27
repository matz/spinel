# A method whose answer is an assignment answers the value it stores, which
# may be a Range an index reads as a span.
class Rows
  def initialize(v) = @rows = [v, 0]
  def pick(a)
    i = @rows[0]
    use(a, i)
  end
  def use(a, i) = a[i]
end
def a1(q) = a2(q)
def a2(q) = u = (a3(q))
def a3(q) = v = (q ? (0..1) : 2)
p Rows.new(a1(true)).pick([1, 2, 3])
def b1(q) = @w = (q ? (1..2) : 0)
p [1, 2, 3][b1(true)]
