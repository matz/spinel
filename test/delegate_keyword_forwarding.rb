# A call on a delegator passes its keywords to the target as keywords, and a
# Hash argument as a positional one
require "delegate"

class T
  def f(a, b = 2, *r, k: 3, **o) = [a, b, r, k, o]
  def g(a, k: 1) = [a, k]
  def h(*a, **kw) = [a, kw]
  def opt(a, h = {}) = [a, h]
  def blk(a, k: 0) = yield(a + k)
end

d = SimpleDelegator.new(T.new)
p d.f(1, 5, 6, k: 7)
p d.f(1, 5, 6, k: 7, z: 8)
p d.g(1, k: 9)
p d.g(1)
p d.h(1, 2, x: 3)
p d.h({y: 1})
p d.h(1, **{})
p d.opt(1, {z: 2})
p d.opt(1, z: 2)
p d.blk(1, k: 2) { |v| v * 10 }
