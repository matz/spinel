# A splat of an Array parameter that is nil spreads nothing: one left out whose default is nil, one a block is
# yielded, and a local read from an instance variable.
def c(r = nil) = "ab".center(5, *r)
p c, c(["-"])
def d(r = nil) = [1.5, 2.5].first(*r)
p d, d([1])
def h(r = nil) = { "a" => 1 }.fetch(*r)
p((h rescue $!.message))
p h(["a"]), h(["b", 2])
def g(r = nil) = [1, 2].first(*r)
p((g([1, 2]) rescue $!.message))

def y; yield [1]; yield nil; end
y { |r| p [5, 6].first(*r) }

class K; def initialize(r = nil) = @r = r
def go = (r = @r; [5, 6].first(*r)); end
p K.new.go, K.new([1]).go
def t(r = nil, *) = "a,b".split(*r)
p t, t([","]), t([/,/, 1])
def o(r = nil) = [[3]].first(*r)
p o, o([1])
