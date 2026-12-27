# reverse_each with a block answers the object it was called on, of its own
# class, on a Hash subclass too; so does a walk called with a splat.
class F < Hash; end
class H < Hash
  def a = reverse_each { |k, v| p k }
  def b(&x) = reverse_each(&x)
  def c = reverse_each { |k, v| return v }
  def d = reverse_each { |k, v| break k }
  def e(*x) = each_with_index(*x) { |(k, v), i| p [k, v, i] }
end
class R < Hash
  def reverse_each(*a, &b) = super(*a, &b)
end
F.new
h = H.new
h[:a] = 1
r = h.reverse_each { |k, v| p k }
p r.class, r[:a]
r[:b] = 5
p h, r.equal?(h)
p h.a.class, h.b { |k, v| p v }.class, h.c, h.d, h.e.class
s = R.new
s[:z] = 1
p s.reverse_each { |k, v| p k }.class
class L < Array
  def reverse_each(*a, &b) = super(*a, &b)
  def push(*a) = super(*a)
end
l = L.new
l << 1 << 2
p l.reverse_each { |x| p x }.class, l.push(3).class, l.push.class
