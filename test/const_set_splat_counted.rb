# const_set with a splat only the run can count: two arguments, or ArgumentError
class A; end
class B; end
def arr(*x) = x
def try; yield; rescue ArgumentError, NameError, TypeError => e; puts "#{e.class}: #{e.message}"; end
module Reg
  def self.add(*a) = const_set(*a)
  def self.add2(a) = self.const_set(*a)
  class << self
    def add3(*a) = const_set(*a)
  end
end
p Reg.add(:Aa, 1), Reg.add("Bb", B), Reg.add2([:Cc, [1, 2]]), Reg.add3("Dd".to_sym, "s")
p %w[Aa Bb Cc Dd].map { |n| Reg.const_get(n + "") }
try { Reg.add }
try { Reg.add(:X) }
try { Reg.add(:X, 1, 2) }
try { Reg.add(:bad, 1) }
try { Reg.add(5, 1) }
n = ["Ee"][0]
p A.const_set(n, *[3]), A.const_get(n)
p A.const_set(*arr("Ff"), *arr(4)), A.const_get("F" + "f")
v = arr(9)
A.const_set(:GG, *v)
p A::GG
p A.constants.sort
k = B
k.const_set(*arr("Hh", 5))
p B.const_get("H" + "h")
try { k.const_set(*arr("Ii")) }
def each_pair_set(l)
  l.each { |pair| A.const_set(*pair) }
end
each_pair_set([["Pp", 1], ["Qq", "two"]])
p A.const_get("P" + "p"), A.const_get("Q" + "q")
{ "Rr" => 1, "Ss" => 2 }.each { |kv| A.const_set(*kv) }
p A.const_get("R" + "r")
def order(x) = (print x, " "; x)
def recv = (print "recv "; A)
recv.const_set(*[order("Tt"), order(1)])
recv.const_set(*order(["Uu", 1]))
p A.const_get("R" + "r")
class Obj; def initialize(v) = @v = v; def to_a = ["Vv", @v]; end
p A.const_set(*Obj.new(3)), A.const_get("V" + "v")
begin; A.const_set(*nil); rescue ArgumentError => e; puts e.message; end
String.const_set(*["Ww", 1].dup)
p String.const_get("W" + "w")
