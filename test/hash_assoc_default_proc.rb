# Hash#assoc compares each key with its argument by ==, as CRuby's does:
# {1.0 => :v}.assoc(1) is [1.0, :v], and {1 => :v}.assoc(1.0) is [1, :v],
# where a lookup by eql? misses both. The key's own == runs, so a key of a
# user class answers through it.
#
# Hash#default_proc= takes a Proc, a Method or nil: anything else is
# CRuby's TypeError "wrong default_proc type X (expected Proc)", whatever
# the argument's static class, and a lambda of an arity other than two is
# "default_proc takes two arguments (2 for n)". A proc of any arity
# installs, and the assignment answers the proc.
def t; yield; rescue TypeError, FrozenError => e; "#{e.class}: #{e.message}"; end

p({1.0 => :v}.assoc(1), {1 => :v}.assoc(1.0), {1.5 => :x, 2.0 => :y}.assoc(2))
p({"a" => 1}.assoc("a"), {"a" => 1}.assoc(:a), {a: 1}.assoc(:a), {a: 1}.assoc("a"), {nil => 1}.assoc(nil))
hp = {1.0 => :v, "s" => 2, nil => 3}
p hp.assoc(1), hp.assoc("s"), hp.assoc(nil), hp.assoc(:none), hp.rassoc(2), hp.rassoc(9)
hi = {1 => :a, 2 => :b}
p hi.assoc(2), hi.assoc(2.0), hi.assoc("2"), hi.assoc(3)

class Key
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Key) && n == o.n
  def hash = 0
  def eql?(o) = false
end
hk = {Key.new(1) => :one, Key.new(2) => :two}
r = hk.assoc(Key.new(2))
p r && r[1], hk.assoc(Key.new(3))

h = {}
p t { h.default_proc = 42 }, t { h.default_proc = "x" }, t { h.default_proc = [1] }
p t { h.default_proc = -> a { }; :ok }, t { h.default_proc = -> a, b, c { }; :ok }, t { h.default_proc = -> { }; :ok }
p t { h.default_proc = -> a, b { 1 }; h[:x] }, t { h.default_proc = ->(a, b = 1) { 2 }; h[:y] }, t { h.default_proc = ->(*r) { 3 }; h[:z] }
p t { h.default_proc = proc { |a| 7 }; h[:p] }, t { h.default_proc = proc { |a, b, c| 8 }; h[:q] }, t { h.default_proc = proc { 9 }; h[:r] }
pr = proc { |hh, k| k.to_s }
p t { (h.default_proc = pr).equal?(pr) }, h[:s], t { h.default_proc = nil; h[:u] }, h.default_proc
hs = {"k" => 1}
p t { hs.default_proc = 3 }, t { hs.default_proc = -> x { }; :ok }, t { hs.default_proc = proc { |hh, k| k * 2 }; hs["ab"] }
hy = {k: 1}
p t { hy.default_proc = 3.5 }, t { hy.default_proc = method(:p); :ok }
p t { g = {a: 1}.freeze; g.default_proc = proc { }; :ok }
# A Method installs by its own arity, which its proc keeps.
def one(a) = a
def two(h, k) = k
p t { hy.default_proc = method(:one); :ok }, t { hy.default_proc = method(:two); :ok }
p method(:one).to_proc.arity, method(:two).to_proc.arity, method(:p).to_proc.arity
