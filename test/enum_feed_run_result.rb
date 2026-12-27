# A finished #next run keeps its own answer: made once, of the values as they were fed, and not seen by another walk.
def fin(e, *f)
  loop { e.next; e.feed f.shift unless f.empty? }
end
s = [1, 2].map
p fin(s, :a, :b)
p fin(s.with_index)
s = (1..2).map
p fin(s, :a, :b), fin(s.with_index), fin(s.with_index.with_index)
s = [1, 2].find
p fin(s, true), fin(s.with_index), fin(s.with_index, nil, 1)
s = [1, 2].map
s.next; s.feed :a
p fin(s.with_index), fin(s.with_index, 5)
s = (1..2).each_with_object([:m])
fin(s, 1, 2)
p fin(s.with_index)
class Sub < Array
  def initialize_copy(o) = raise("copied")
  def initialize_dup(o) = raise("dupped")
end
e = [1, 2].flat_map
z = Sub.new([7, 8])
e.next; e.feed z
p e.next
z << 9
e.feed 3
p fin(e)
[(1..2).group_by, [1, 2].group_by, [1, 2].group_by.with_index].each do |g|
  k = +"a"
  g.next; g.feed k
  g.next; k << "b"; g.feed k
  r = fin(g)
  p r, r.keys.map(&:frozen?), k.frozen?
end
[[1, 2].map, (1..2).select, {a: 1}.select, {a: 1}.map, [1, 2].partition, [1, 2].each, [1, 2].each_with_object([]), [1, 2].map.with_index, [1].group_by].each do |q|
  a = fin(q)
  b = fin(q)
  c = begin; q.peek; rescue StopIteration => x; x.result; end
  p [a.equal?(b), b.equal?(c)]
  q.rewind
  p q.next, fin(q).equal?(a), q.to_a, q.size
end
e = [1, 2].map
r = fin(e, 1, 2)
r << 3
p fin(e)
p e.each { |x| x * 2 }, e.with_index.to_a, e.inspect
o = [1, 2].each_with_object([5])
fin(o)
p o, o.each { |x, m| m << x }
class Pair
  def initialize(a) = @a = a
  def to_ary = @a
end
e = [1, 2].flat_map
a = [1, 2]
e.next; e.feed Pair.new(a)
e.next; a << 3; e.feed Pair.new(nil)
r = fin(e)
p r[0, 2], r.size, r[2].class
