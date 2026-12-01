# with_index with a block on a stored Enumerator returns what the
# Enumerator's method returns: each_with_object its memo, sort_by the
# elements in the order of the block's keys, reverse_each, each_slice and
# each_cons the receiver, and find, filter_map, flat_map, partition,
# group_by, min_by and max_by their answers; the blockless forms are
# labeled with their method
def v(e)
  x = e.with_index { |a, i| [a, i] }
  x
end
p v([5, 6].each_with_object([]))
m = []
p v([5, 6].each_with_object(m)).equal?(m)
p v([6, 5, 7].sort_by)
def k(e)
  x = e.with_index(1) { |a, i| -i }
  x
end
p k([6, 5, 7].sort_by)
p v({b: 2, a: 1}.sort_by)
p v([5, 6].reverse_each)
p v([5, 6, 7].each_slice(2))
p v([5, 6, 7].each_cons(2))
e = [5, 6].each_with_object([])
p e
p e.to_a
p e.size
p e.map { |x, memo| x * 2 }
p [6, 5].reverse_each.with_index.to_a
def f(e)
  x = e.with_index { |a, i| i == 0 ? a : nil }
  x
end
def g(e)
  x = e.with_index { |a, i| -a }
  x
end
p f([5, 6].find), f([5, 6].filter_map), f([5, 6].flat_map), f([5, 6].partition), f([5, 6].group_by)
p g([5, 6, 7].min_by), g([5, 6, 7].max_by), g([5, 5].max_by), g([5, 5].min_by)
p f((1..3).find), f((1..3).group_by)
def h(e)
  x = e.with_index { |a, i| [a, [i]] }
  x
end
p h([5, 6].flat_map)
p [5, 6].find, [5, 6].filter_map, [5, 6].flat_map, [5, 6].partition, [5, 6].group_by
p [5, 6].min_by, [5, 6].max_by, (1..3).find
p [5, 6].find.to_a, [5, 6].group_by.size, [5, 6].min_by.map { |x| x }
p [5, 6].find { |x| x > 5 }, [5, 6].find(-> { 0 }).to_a
# detect and collect_concat keep their names
p [1].detect, [1].collect_concat, (1..2).detect
x = [1, 2].detect
p x.with_index { |a, i| i == 1 }
y = [[1, 2], [3]].collect_concat
p y.with_index { |a, i| a + [i] }
# an each_with_object Enumerator shows its memo as it is now
memo = []
ewo = [5, 6].each_with_object(memo)
memo << 9
p ewo
# flat_map takes what a program's object answers to to_ary
class PairAry
  def initialize(a) = @a = a
  def to_ary = @a
end
class BadAry
  def to_ary = 3
end
def fm(e, &b)
  x = e.with_index(&b)
  x
end
p fm([5, 6].flat_map) { |a, i| PairAry.new([a, i]) }
begin
  fm([5].flat_map) { |a, i| BadAry.new }
rescue TypeError => err
  p err.message
end
# flat_map splices a block's Array as it is when the block returns it
def fmc(e)
  acc = []
  x = e.with_index { |a, i| acc.clear; acc << a; acc }
  x
end
p fmc([5, 6].flat_map)
# a blockless call on a stored Enumerator leaves that Enumerator as it was
s = [5, 6].each
g = s.group_by
p g.equal?(s), s
p s.with_index { |a, i| a }
# each and the end of next on an each_with_object Enumerator give the memo
w = [1].each_with_object([])
p w.each { |x, m| m << x * 2 }
w2 = [1].each_with_object([])
w2.next
begin
  w2.next
rescue StopIteration => stop
  p stop.result
end
# flat_map converts a block's object through to_ary as the block returns it
class SharedAry
  SH = []
  def initialize(x) = @x = x
  def to_ary
    SH.replace([@x])
    SH
  end
end
p fm([5, 6].flat_map) { |a, i| SharedAry.new(a) }
calls = []
begin
  fm([5, 6].flat_map) { |a, i| calls << i; i == 0 ? BadAry.new : [a] }
rescue TypeError => err
  p err.message, calls
end
# a to_ary that returns nil is asked once for each value
$n = 0
class NilAryCount
  def to_ary
    $n += 1
    nil
  end
end
r = fm([5, 6].flat_map) { |a, i| NilAryCount.new }
p r.size, $n
# group_by copies a String key as the block returns it
key = +""
gk = [5, 6].group_by
p gk.with_index { |a, i| key.replace(i == 0 ? "a" : "b"); key }
