# The only Range of Strings reaches the methods the program defines in
# Range through a parameter chain, an ivar and a reader, so its kind is
# known rounds after the Integer Ranges have typed the methods: every
# method of the reopening still takes self boxed, and the values kept
# from the Integer calls (a local, an Array, an ivar) hold either kind.
class Range
  def me = self
  def lo = first
  def pairs
    each { |x| yield x, x }
    self
  end
  def keep(acc)
    acc << self
    acc
  end
  def same?(o) = (self == o)
  def helper = describe(self)
  def firsts(n) = to_a.take(n)
end
def describe(r) = "<#{r.first}|#{r.last}>"
class Reg
  attr_reader :last_lo, :seen
  def initialize; @seen = []; @last_lo = nil; end
  def note(r)
    @last_lo = r.lo
    @seen << r.me
    r
  end
end
x = (1..3).me
y = x.lo
ary = [(2..4).me, (5..6).me]
reg = Reg.new
reg.note(1..2)
acc = (7..9).keep([])
p x, y, ary, reg.last_lo, reg.seen, acc
p (1..3).same?(1..3), (1..3).helper, (1..5).firsts(2)
(1..2).pairs { |a, b| p a + b }
# the non-Integer Range arrives late, through three hops
def h1(v) = v
def h2(v) = h1(v)
def h3(v) = h2(v)
class Late
  def initialize(v) = @v = h3(v)
  def v = @v
end
l = Late.new("p".."r")
s = l.v
p s.me, s.lo, s.helper, s.firsts(2), s.same?("p".."r")
s.pairs { |a, b| p a + b }
reg.note(s)
p reg.last_lo, reg.seen
p s.keep([])
