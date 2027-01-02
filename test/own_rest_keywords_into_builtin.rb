# A method's own rest and keywords handed to a builtin from a block (`(*, **)` too), to a Float whose name the method
# has, and its block to a value or a block form where only an alias brings one.
class W
  def initialize(a) = (@a = a; @m = Mutex.new)
  def first(*, **) = @m.synchronize { @a.first(*, **) }
  def last(*, **, &) = @m.synchronize { @a.last(*, **, &) }
  def idx(*a, &b) = @a.index(*a, &b)
  alias pos idx
  def find_index(*, &) = @a.find_index(*, &)
  alias at find_index
end
w = W.new([3, 4, 5])
p w.first, w.first(2), w.last, w.last(1)
p w.pos(4), w.pos { |x| x == 5 }, w.idx(3)
p w.at(4), w.at { |x| x == 5 }, w.find_index(3)
class F
  def initialize(v) = @v = v
  def round(*a, **k) = @v.round(*a, **k)
  def floor(*, **) = @v.floor(*, **)
end
f = F.new(2.5)
p f.round, f.round(1), f.round(half: :even), f.round(0, half: :down), f.floor, f.floor(1)
