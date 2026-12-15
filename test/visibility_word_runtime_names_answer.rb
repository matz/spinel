# private, public and protected with several names the run gives answer an
# Array of their arguments, as CRuby's do (one name answers that name).
class C
  def a = 1; def b = 2; def c = 3
  def self.pv2(n, m) = private(n, m)
  def self.pb3(n, m, o) = public(n, m, o)
  def self.pt1(n) = protected(n)
end
ns = [:a, :b, "c"]
p C.pv2(ns[0], ns[2])
p (C.new.a rescue :priv), (C.new.c rescue :priv)
p C.pb3(ns[0], ns[1], ns[2])
p C.new.a, C.pt1(ns[1])
x = C.pv2(ns[1], ns[0])
p x.size, x
