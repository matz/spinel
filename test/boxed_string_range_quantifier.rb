# any?, all?, none? and one? with no block on a String Range held in a
# mixed Array (a boxed receiver) walk its members, as each does: the walk
# read the Range as empty, so any? answered false and none? true. A Range
# of the program's objects counts each member once, and the walk stops where
# the answer is settled, so an endless Range answers.
class V
  include Comparable
  attr_reader :n
  def initialize(n); @n = n; end
  def succ; V.new(@n + 1); end
  def <=>(o); @n <=> o.n; end
end
r = [1, ("a".."c")][1]
p r.any?, r.all?, r.none?, r.one?
p r.any?(String), r.all?(String), r.none?(String), r.one?(String)
p r.any?("b"), r.none?("z"), r.one?(/b/)
e = [1, ("b"..."b")][1]
p e.any?, e.all?, e.none?, e.one?
o = [1, (V.new(1)..V.new(3))][1]
p o.any?, o.all?, o.none?, o.one?, o.one?(V)
p [1, ("a".."c")].map { |v| v.any? rescue $!.class }
u = [1, ("a"..)][1]
p u.any?, u.none?, u.one?(/b|c/), u.all?(/[a-c]/), u.any?(String)
w = [1, (1..)][1]
p w.any?, w.none?(3), w.one?(2..3), w.all?(Float)
