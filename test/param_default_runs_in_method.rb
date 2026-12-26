# A parameter default that returns, yields, asks block_given? or reads a
# local an earlier default wrote runs in the method's own frame, as in CRuby.
def dflt(a, b = (return :early; 1)) = [a, b]
p dflt(1), dflt(1, 2)

def ret_blk(v = [1].each { return :r }) = v
p ret_blk

def n(a = (y = 10), b = y) = [a, b]
p n, n(1), n(1, 2)

def kw(a: (y = 1), b: y) = [a, b]
p kw, kw(a: 5), kw(b: 7)

def bg(x = block_given?) = x
p bg, bg {}, bg(:given) {}

def yd(x = yield) = x
p yd { 5 }, yd(6)

class A
  def self.g(x = block_given?) = x
end
p A.send(:g) { 6 }, A.g

def lam(v = -> { return 4 }.call) = v
p lam

def same(a = (y = 10; y + 1)) = a
p same

def ordered((x, y), seed: (x = 3), before: x) = [seed, before, x, y]
p ordered([7, 8])
# self.block_given? in a default asks the method's own block too
def pd_self_bg(x = self.block_given?) = x
p pd_self_bg {}, pd_self_bg
