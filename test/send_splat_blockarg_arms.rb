# `__send__(m, *a, &b)` -- a delegator's method_missing -- over an Array:
# the splat's per-size arms reset the dispatch's arm and dropped the name it
# is found by, so the dispatch had no case at all; and `max(*a, &b)` read
# the splat as max(n), reversing a bare max's Integer
def f(m, *a, &b) = [3, 1, 2].__send__(m, *a, &b)
p f(:max)
p f(:max, 2)
p f(:first, 2)
p f(:sum)
p f(:map) { |x| x * 2 }

def g(*a, &b) = [3, 1, 2].max(*a, &b)
p g
p g(2)
p g { |x, y| y <=> x }
p g(2) { |x, y| y <=> x }
def n(*a, &b) = [3, 1, 2].min(*a, &b)
p n
p n(2) { |x, y| y <=> x }

# of the elements that compare equal, a bare max answers the first (a sort
# read from its far end answered the last)
def ties(*a, &b) = [[1, :a], [1, :b], [0, :c]].max(*a, &b)
p ties { |x, y| x[0] <=> y[0] }
p [1, 2].max(*[]) { 0 }
def rmax(*a, &b) = (1..4).max(*a, &b)
p rmax { |x, y| (x % 2) <=> (y % 2) }
p rmax(1) { |x, y| x <=> y }

# the splat is read before the comparator runs, as CRuby reads a call's
# arguments: a count of 0 does not call it, a nil count is a bare max, and
# a comparator that empties the splat does not change the count
p [1, 2].max(*[0]) { |x, y| raise "called" }
p [1, 2].min(*[0]) { |x, y| raise "called" }
p g(0) { |x, y| raise "called" }
p [1, 2].max(*[nil]) { |x, y| x <=> y }
p [1, 2].min(*[nil]) { |x, y| x <=> y }
cnt = [1]
p [1, 2].max(*cnt) { |x, y| cnt.clear; x <=> y }
cnt = [1]
p [1, 2].min(*cnt) { |x, y| cnt.clear; x <=> y }

# only a lone nil is no count: two arguments are refused as max's are
begin
  [1, 2].min(*[nil, 1]) { |x, y| x <=> y }
rescue ArgumentError => e
  p e.message
end
# under &., a nil receiver skips the splat, and a non-nil one is read once
def sn_recv(v) = v
cnt = [1]
p sn_recv(nil)&.max(*(cnt.clear)) { |x, y| x <=> y }
p cnt
r = nil
p r&.min(*(cnt.clear)) { |x, y| x <=> y }
p cnt
p sn_recv([3, 1, 2])&.max(*cnt) { |x, y| x <=> y }

# a count written as itself is read the same way: 0 sorts nothing, nil is
# no count, and of the pairs that compare equal max(2) answers them in order
p [1, 2].max(0) { |x, y| raise "called" }
p [1, 2].min(0) { |x, y| raise "called" }
p [3, 1, 2].max(nil) { |x, y| x <=> y }
p [[1, :a], [1, :b], [0, :c]].max(2) { |x, y| x[0] <=> y[0] }

# only nil itself is no count: an object whose == answers true for nil is
# a count, converted by to_int
class NilEqualCount
  def ==(o) = o.nil? || super
  def to_int = 2
end
p [3, 1, 2].max(NilEqualCount.new) { |x, y| x <=> y }
p [3, 1, 2].min(*[NilEqualCount.new]) { |x, y| x <=> y }
# nor is one whose nil? answers true: nil is told by identity
class NilClaimingCount
  def nil? = true
  def to_int = 2
end
p [3, 1, 2].max(NilClaimingCount.new) { |x, y| x <=> y }
p [3, 1, 2].min(*[NilClaimingCount.new]) { |x, y| x <=> y }
p [3, 1, 2].max(nil) { |x, y| x <=> y }
