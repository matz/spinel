# A block given to any?, find and the like on a receiver whose class only the
# run time knows, in a program where a class defines each itself: the block is
# a Proc there. An Enumerator's step that yields several values gave it the
# wrong ones: `|x|` took the pair of an each_with_index, and `|x, y|` had nil
# for the second value of a generator's step.
class Two
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    self
  end
end

SEEN = []
def note(v, answer)
  SEEN << v
  answer
end

def quantifiers(t)
  t.any? { |x| note(x, false) }
  t.any? { |x, y| note([x, y], false) }
  t.all? { |*r| note(r, true) }
  t.none? { |x, *r| note([x, r], false) }
  t.one? { |(x, y), z| note([x, y, z], false) }
end

def counts(t)
  t.count { |x| note(x, false) }
  t.count { |x, y| note([x, y], false) }
  t.find_index { |*r| note(r, false) }
  t.take_while { |x, y| note([x, y], true) }
end

def maps(t)
  t.flat_map { |x| note(x, [1]) }
  t.flat_map { |x, y| note([x, y], [1]) }
  t.filter_map { |x, y| note([x, y], 1) }
  t.filter_map { |*r| note(r, 1) }
end

def items(t)
  t.find { |x| note(x, false) }
  t.find { |x, y| note([x, y], false) }
  t.partition { |x| note(x, true) }
  t.group_by { |x, y| note([x, y], 1) }
  t.min_by { |*r| note(r, 1) }
  t.drop_while { |x, y| note([x, y], true) }
end

def show(name)
  puts "#{name}: #{SEEN.inspect}"
  SEEN.clear
end

{
  gen: Enumerator.new { |y| y.yield 1, 2; y.yield 3, 4 },
  one: Enumerator.new { |y| y << 1; y << [3, 4] },
  each_with_index: [5, 6].each_with_index,
  with_index: [5, 6].each.with_index(7),
  pairs: [[1, 2], [3, 4]],
  hash: { 1 => 2, 3 => 4 },
  hash_each: { 1 => 2, 3 => 4 }.each,
  two: Two.new,
  ints: [5, 6]
}.each do |name, t|
  quantifiers(t)
  show("#{name} quantifiers")
  counts(t)
  show("#{name} counts")
  maps(t)
  show("#{name} maps")
  items(t)
  show("#{name} items")
end

# the answers, and what y.yield answers in the generator's own body
[Enumerator.new { |y| p y.yield(1, 2); p y.yield(3, 4); :done }, [9]].each do |t|
  p t.any? { |x, y| y == 4 }
  p t.find { |x, y| y == 4 }
  p t.count { |x| x == 3 }
end
p Two.new.any? { |x, y| y == 4 }
