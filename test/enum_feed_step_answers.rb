# A fed value is the block's answer as its step ends: compared or converted once, then, and not at the walk's end.
def fin(e, *f)
  loop { e.next; e.feed f.shift unless f.empty? }
end
class Once
  def initialize = @n = 0
  attr_reader :n
  def to_ary = (@n += 1) == 1 ? nil : [99]
end
[[1, 2].flat_map, [1, 2].flat_map.with_index].each do |e|
  o = Once.new
  r = fin(e, o, [])
  p r.size, r[0].equal?(o), o.n
end
%i[min_by max_by minmax_by].each do |m|
  e = [1, 2, 3].public_send(m)
  k = +"b"
  e.next; e.feed k
  e.next; e.feed "c"
  e.next; k.replace("z"); e.feed "d"
  p fin(e)
end
e = [1, 2, 3].min_by
k = [5]
e.next; e.feed k
e.next; k[0] = 0; e.feed [3]
e.next; e.feed [4]
p fin(e)
e = [1, 2, 3].min_by
e.next; e.feed 1
e.next; e.feed "a"
begin; e.next; rescue ArgumentError => x; p x.message; end
e = [1, 2, 3].min_by
e.next; e.feed 1
e.next
begin; e.next; rescue ArgumentError => x; p x.message; end
e = [1, 2, 3].map
e.next; e.next; e.feed :b
p fin(e)
e = [1, 2, 3].sort_by.with_index
p fin(e, 3, 1, 2)
e = [1, 2, 3].group_by
e.next; e.feed :a; e.peek; e.peek; e.next; e.feed :b; e.peek; e.next; e.feed :a
p fin(e)
e = [1, 2, 3].map
e.next; e.feed 1
p e.to_a, e.map { |x| x }, e.with_index.to_a, e.size
e.next; e.feed 2; e.next
p fin(e), e.to_a, e.each { |x| x + 1 }
# the elements are the ones the run read, though the Array has changed since
a = [1, 2, 3]
e = a.select
e.next; e.next
a[0] = 9; a << 4
e.feed true
e.next; e.feed true
p e.next
p fin(e)
a = [1, 2, 3]
e = a.select.with_index
e.next; e.next; a << 4; e.feed true
p fin(e)
e = [1, 2, 3].select
e.next; e.next; e.feed 1
p fin(e)
h = { a: 1, b: 2 }.select
h.next; h.next; h.feed true
p fin(h)
# an answer that raises ends the run: the next one starts over
[[1, 2, 3].min_by, [1, 2, 3].minmax_by.with_index, (1..3).max_by, { a: 1, b: 2, c: 3 }.min_by].each do |e|
  e.next; e.feed 1
  e.next; e.feed "a"
  begin; e.next; rescue ArgumentError; puts "raised"; end
  p e.next
  e.feed 5
  p e.next
  e.feed 4
  p fin(e, 9)
end
e = [1, 2, 3].min_by
e.next; e.feed 1
e.next; e.feed "a"
begin; e.peek; rescue ArgumentError; puts "raised"; end
p e.peek, e.next, e.next
o = Object.new
def o.to_ary = raise("to_ary")
e = [1, 2].flat_map
e.next; e.feed o
begin; e.next; rescue RuntimeError => x; p x.message; end
p e.next, fin(e)
