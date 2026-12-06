# A SimpleDelegator call hands its keywords on to the target as keywords,
# and a Hash argument as a positional Hash.
require "delegate"
def t = (yield) rescue [$!.class, $!.message]

class Pt
  def kw(a, b: 2, **rest) = [a, b, rest]
  def req(a, b:) = [a, b]
  def opt(a, h = {}) = [a, h]
  def rest(*r) = r
  def blk(a, k: 0) = yield(a + k)
end

s = SimpleDelegator.new(Pt.new)
p s.kw(1), s.kw(1, b: 9), s.kw(1, b: 9, c: 3), s.kw(1, c: 3)
p s.req(1, b: 4)
p s.opt(1), s.opt(1, x: 2), s.opt(1, { x: 2 })
p s.rest(1, 2), s.rest(1, k: 2)
p s.blk(1, k: 10) { |v| v * 2 }
p t { s.kw(1, { b: 9 }) }
p t { s.nope(1, b: 2) }

