# inject and reduce with a Symbol the run gives call the method it names,
# a program class's too.
class G
  attr_reader :n
  def initialize(n) = @n = n
  def mul(o) = G.new(n * o.n)
  def +(o) = G.new(n + o.n)
  private def hide(o) = o
end
s = [:mul, 1][0]
p [G.new(2), G.new(3)].inject(G.new(4), s).n
p [G.new(2), G.new(3)].reduce(s).n
t = [:+, 1][0]
p [G.new(2), G.new(3)].inject(t).n
p [1, 2, 3].inject(t)
p [1, "a", 2.5][0, 1].inject(t)
u = [:hide, 1][0]
begin
  [G.new(1), G.new(2)].inject(u)
rescue NoMethodError => e
  p e.message
end
v = [:mul, 1][0]
p [G.new(5)].inject(v).n
p [].inject(v)
p [G.new(2), G.new(3)].map { _1 }.inject(G.new(1), v).n
def fold(arr, op) = arr.inject(op)
p fold([1, 2, 3], :*)
p fold([G.new(2), G.new(5)], :mul).n
p({a: 1, b: 2}.inject([:+, 0][0]))
begin
  [1, 2].inject([3, 0][0])
rescue TypeError => e
  p e.message
end
