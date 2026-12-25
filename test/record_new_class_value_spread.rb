# `new(*r, **k)` on a Struct or Data class value (self in its class
# method) builds the record from both spreads.
T = Struct.new(:a, :b)
class T; def self.mk(*r, **k) = self.new(*r, **k); end
K = Struct.new(:a, :b, keyword_init: true)
class K; def self.mk(*r, **k) = self.new(*r, **k); end
D = Data.define(:a, :b)
class D; def self.mk(*r, **k) = self.new(*r, **k); end
p T.mk(5, 6), T.mk(7), T.mk(a: 1, b: 2)
p K.mk(a: 3, b: 4)
p D.mk(1, 2), D.mk(a: 3, b: 4)
# The class is a parameter, and the members were typed by another
# construction (`P2.new(1.5, "x")`): the spreads' values are not of
# those types, and they were stored as such ([1.0, ""]).
P2 = Struct.new(:a, :b)
K2 = Struct.new(:a, :b, keyword_init: true)
D2 = Data.define(:a, :b)
def build(klass, *r, **k) = klass.new(*r, **k)
def build_b(klass, *r) = klass.new(*r, b: "kw")
p P2.new(1.5, "x"), K2.new(a: 1.5, b: "x"), D2.new(1.5, "x")
p build(P2, 1, 2), build(P2, :s), build(P2, 1, k: 2)
p build(K2, a: [1], b: nil), build(D2, 1, :z), build(D2, a: "s", b: 2)
p build_b(P2, 1), build_b(K2)
