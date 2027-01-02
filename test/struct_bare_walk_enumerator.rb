# In a Struct's own methods, values_at and the walks with no block (each, each_pair, each_with_index) called bare

S = Struct.new(:a, :b) do
  def v = values_at(0, 1)
  def v2 = values_at(1)
  def v3 = values_at(0..1)
  def m = each.map { |x| x + 1 }
  def n = each.next
  def w(&b) = each(&b)
  def z = each_with_index.map { |x, i| x * i }
  def q = each_pair.map { |k, v| [v, k] }
  def r = [1].map { each.to_a }
  def sz = each.size
end
s = S.new(3, 4)
p s.v, s.v2, s.v3, s.m, s.n, s.z, s.q, s.r, s.sz
s.w { |x| p x }
class T < Struct.new(:a)
  def each = yield(9)
  def y = each_with_index.to_a
  def x = map { |v| v }
end
p T.new(1).x, T.new(1).y
class U < Struct.new(:each)
  def g = each
end
p U.new(5).g
class V < S
  def g = [each.to_a, values_at(0)]
end
p V.new(1, 2).g
