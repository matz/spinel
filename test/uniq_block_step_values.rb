# Enumerable#uniq gives its block the values of an Enumerator's step one by one,
# as map does, and keeps the whole step. |x| took the Array of them over a
# generator, and over each_with_index the index was gone from what was kept.
gen = Enumerator.new { |y| y.yield 1, 2; y.yield; y.yield 3, 2; y.yield 1, 5; y.yield [1]; y.yield nil }
p gen.uniq
p gen.uniq { |x| x }
p gen.uniq { |x, y| y }
p gen.uniq { |*a| a.size }
p gen.uniq { |x, *r| r }
p gen.uniq { it }
p gen.uniq { _1 }
p gen.uniq { [_1, _2] }
p Enumerator.new { |y| y.yield 1; y.yield nil; y.yield 2 }.uniq(&:class)
p gen.uniq { 1 }
e = [5, 6, 5].each_with_index
p e.uniq, e.uniq { |x| x }, e.uniq { |x, i| i % 2 }, e.uniq { |*a| a }, e.uniq { it }, e.uniq(&:+)
p [5, 6, 5].each.uniq { |x| x }
p (1..4).each_slice(2).uniq { |x| x.size }
p (1..4).each_cons(2).uniq { |a, b| a % 2 }
p "abca".each_char.uniq { |c| c }
p [[1, 2], [3, 2]].each.uniq { |a| a }
p [[1, 2], [3, 2]].each.uniq { |a, b| b }
p({ a: 1, b: 1 }.each.uniq { |k, v| v })
procs = []
e.uniq { |x| procs << -> { x }; x }
p procs.map(&:call)
r = e.uniq { |x| next 0 if x == 6; x }
p r
p e.uniq { |x| break x if x == 6; x }
p gen.uniq { |x| break x if x == 3; x }
x = 9
e.uniq { |x| x }
p x
k = e.uniq { |a| a }
k[0] << 1
p k, e.to_a

# a receiver known only at run time
[gen, [5, 6, 5].each_with_index, [5, 6, 5], [[1, 2], [3, 2]], [[1, 2], [3, 2]].each, 1..3, { a: 1, b: 1 }, { a: 1, b: 1 }.each_with_index].each do |t|
  p t.uniq
  p t.uniq { |x| x }
  p t.uniq { |x, y| y }
  p t.uniq { |*a| a.size }
  p t.uniq { |x, *r| r }
  p t.uniq { it }
  p t.uniq { _1 }
  p t.uniq { [_1, _2] }
  p t.uniq { 1 }
  t.uniq { |x| x }.each { |v| p v.frozen? unless v.is_a?(Integer) }
end

# beside a class of its own #each, and with the block passed on
class Two
  include Enumerable
  def each
    yield 1, 2
    yield 3, 2
    yield 1, 5
  end
end
def pass(t, &b) = t.uniq(&b)
[Two.new, gen, [5, 6, 5].each_with_index, [5, 6, 5], [[1, 2], [3, 2]]].each do |t|
  p t.uniq
  p t.uniq { |x| x }
  p t.uniq { |x, y| y }
  p t.uniq { |*a| a.size }
  p pass(t)
  p pass(t) { |x| x }
end
# a block passed on to a receiver known only at run time takes the same values
def pass_anon(t, &) = t.uniq(&)
[gen, e, [5, 6, 5], [[1, 2], [3, 2]], { a: 1, b: 1 }].each do |t|
  p pass(t) { |x| x }
  p pass(t) { |x, y| y }
  p pass(t) { |*a| a }
  p pass(t) { |x, *r| r }
  p pass_anon(t) { |x, y = 9| y }
  p pass(t, &proc { |x, y| [x, y] })
  p pass(t) { |x, y| break [x, y] }
end
