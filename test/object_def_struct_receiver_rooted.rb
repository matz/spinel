# spinel: gc-stress
# A method of Object, or of Kernel, called on a Rational, a Complex or a Range that a literal or a variable holds: the
# receiver is boxed into a new cell, which the arguments built beside it (a rest Array, a default) leave alive.
class Object
  def full(a, b = 2, *c, k: 3) = [to_s, a, b, c, k]
  def left_out(a = "p#{1}") = [to_s, a]
  def rest(*c) = [to_s, c]
  def key(k: [1, 2]) = [to_s, k]
  def keys(*a, **o) = [to_s, a, o]
  def block(*c, &b) = [to_s, c, b&.call(1)]
  def yielding(*c) = [to_s, c, yield(1)]
  def own(a = self, *c) = [a.to_s, c]
end
module Kernel
  def kern(a, *c) = [to_s, a, c]
end

def on(v)
  p v.full(1), v.full("q#{1}", 3r, "x" + "y", 2i, k: 1r)
  p v.left_out, v.rest, v.rest(1, 3r), v.key, v.key(k: 3r)
  p v.keys, v.keys(1, z: 3r), v.block(1), v.block(3r) { |x| [x] }
  p v.yielding(1) { |x| "r#{x}" }, v.own, v.own(1, 2), v.kern(1)
end
[3r, 2i, 1..2, Time.at(0).utc, 5, 1.5, :a, "s", nil].each { |v| on(v) }

p 3r.full(1), 2i.full(1), (1..2).full(1), ("a".."b").full(1), (1.0..2.0).full(1), Time.at(0).utc.full(1)
p 5.full(1), 1.5.full(1), :a.full(1), (2**70).full(1)
p 3r.left_out, 2i.left_out, (1..2).left_out
p 3r.rest, 2i.rest(1), (1..2).rest(2, 3)
p 3r.key, 2i.key, (1..2).key(k: 1r)
p 3r.keys(1, z: 3r), 2i.keys, (1..2).keys(z: 1)
p 3r.block(1), 2i.block(3r) { |x| [x] }, (1..2).block { |x| [x] }
p 3r.yielding(1) { |x| [x] }, 2i.yielding { |x| [x] }, (1..2).yielding(2) { |x| [x] }
p 3r.own, 2i.own, (1..2).own, 3r.kern(1), 2i.kern(1, 2), (1..2).kern(1)

r = 3r
c = 2i
g = 1..2
p r.full(1), c.full(1), g.full(1)
p 3r.send(:full, 1), 2i.send(:rest, 1), (1..2).send(:keys, 1, z: 2), r.public_send(:left_out)

class Holder
  def initialize = (@r = 3r; @c = 2i; @g = 1..2)
  def go = [@r.full(1), @c.rest(1), @g.left_out]
end
p Holder.new.go
