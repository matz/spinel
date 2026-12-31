# A parameter that holds a proc and is written another in the method answers what either of them does: the caller's
# proc, or block, as well as the one the method writes.
def bv(t, &b)
  w = proc { b = proc { |x| "s#{x}" } }
  w.call if t == 0
  b.call(t)
end
p bv(3) { |x| x * 2 }, bv(0) { |x| x * 2 }
def opt(t, f = proc { |x| x + 1 })
  f = proc { |x| [x] } if t == 0
  f.call(t)
end
p opt(3), opt(0), opt(3, proc { |x| x.to_s }), opt(3, ->(x) { nil })
def mp(t, &b)
  b = proc { |x| [:new, x] } if t[0] == 0
  t.map(&b)
end
p mp([3]) { |x| x * 2 }, mp([0]) { |x| x * 2 }, mp([3], &:to_s)
def no(&b)
  b ||= proc { "none" }
  b.call
end
p no, no { 1 }, no { nil }, no { 2.5 }
class K
  def initialize(&b) = @b = b
  def go(&b)
    b = @b unless b
    b.call(4)
  end
end
p K.new { |x| x + 1 }.go, K.new { |x| x + 1 }.go { |x| "own#{x}" }
def pos(t, b)
  b = proc { |x| "s#{x}" } if t == 0
  b.call(t)
end
p pos(3, proc { |x| x * 2 }), pos(0, proc { |x| x * 2 })
