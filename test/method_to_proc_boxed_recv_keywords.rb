# Method#to_proc of a boxed receiver's Method hands keywords on.
class Box
  def get(a, k: 10) = [a, k]
  def opts(a, **kw) = [a, kw]
  def plain(a, b = 2) = [a, b]
end
class Other
  def get(a, k: 20, j: 0) = [:other, a, k, j]
end
pb = [Box.new, nil][0].method(:get).to_proc
p pb.call(1, k: 3)
p pb.call(1)
p pb.(5, k: 7)
po = [Other.new, 1][0].method(:get).to_proc
p po.call(1, j: 4)
pk = [Box.new, 1][0].method(:opts).to_proc
p pk.call(2, x: 1, y: 2)
p pk.call(2)
pp2 = [Box.new, 1][0].method(:plain).to_proc
p pp2.call(1)
p pp2.call(1, {z: 1})
p [[1], [2]].map(&[Box.new, nil][0].method(:get)) rescue p $!.class
begin
  pb.call(1, q: 3)
rescue ArgumentError => e
  p e.message
end
