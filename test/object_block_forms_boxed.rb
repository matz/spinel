# Object's method with a block on a boxed value: the block's optional, rest,
# trailing, keyword, destructured and numbered parameters bind what the
# method yields, fewer and more values than parameters.
class Object
  def each_with_object(m, &b) = b.call(m)
  def upto(a) = yield(a, 2)
  def each_slice(a) = yield([a, 2])
  def downto(a, &b) = b.call(a, 2, 3)
end

VS = [:q, 1.5]
v = [VS[0], [1]].first

v.each_with_object(7) { |z, w = 4| p [z, w] }
v.each_with_object(7) { |z, *w| p [z, w] }
v.each_with_object(7) { |z, *r, q| p [z, r, q] }
v.each_with_object(7) { |z, q, k: 5| p [z, q, k] }
v.each_with_object(7) { |(z, w), q| p [z, w, q] }
v.each_with_object(7) { p _1 }
v.each_with_object(7) { p it }

u = [VS[1], 1].first
u.upto(4) { |z| p z }
u.upto(4) { |z, w = 9| p [z, w] }
u.upto(4) { |z, w = 9, q| p [z, w, q] }
u.upto(4) { |*w| p w }
u.upto(4) { |z, w, q| p [z, w, q] }
u.upto(4) { p [_1, _2] }

v.each_slice(4) { |z| p z }
v.each_slice(4) { |z, w = 9| p [z, w] }
v.each_slice(4) { |z, *w| p [z, w] }
v.each_slice(4) { |(z, w), q| p [z, w, q] }

u.downto(4) { |z, w = 9| p [z, w] }
u.downto(4) { |z, *r, q| p [z, r, q] }
u.downto(4) { |z, **o| p [z, o] }

# the builtin's own yield beside them
[[1, 2], [3, 4], 5].each_slice(2) { |z, *w| p [z, w] }
[1, 3].each { |i| [i, VS[0]].first.upto(3) { |z, w = 4| p [z, w] } }
