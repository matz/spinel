# `&method(:m)` written in the call hands self's method to the iterator.
def t(x) = x
p [1].each_slice(1).map(&method(:t))
def u(x) = [x]
class K
  def initialize(n) = @n = n
  def add(x) = x
  def run
    p [1, 2].each_slice(1).map(&method(:add))
    p [1, 2].each_cons(2).flat_map(&self.method(:add))
    p (1..3).each_slice(2).to_a.select(&method(:add))
    [3].each_slice(1).each(&method(:show))
  end
  def show(x) = p(x)
end
K.new(1).run
p [[1], [2]].each.map(&method(:u))
