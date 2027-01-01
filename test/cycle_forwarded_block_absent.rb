# cycle given the method's own block, called without one: an Enumerator of every round
class Two
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
Pair = Struct.new(:a, :b)
def pick(*a) = a[ARGV.size]
def splat(t, *a, &b) = t.cycle(*a, &b)
def count(t, n = nil, &b) = t.cycle(n, &b)

[[3, 1, 2], { a: 1 }, 1..3, "a".."c", [3, 1].each, Two.new, Pair.new(1, 2)].each do |t|
  p splat(t, 2).first(5)
  p splat(t).first(5)
  p count(t, 2).first(5)
end
p splat([3, 1, 2], 2).to_a, splat({ a: 1 }, 2).to_a, splat(1..2, 2).to_a, splat(Two.new, 2).to_a
p count({ a: 1, b: 2 }).first(3), count(1..2).first(3)
p splat(pick([3, 4], 1), 2).to_a

p splat([1, 2], 2), splat([1, 2]), splat(1..3, 2)
p splat([1, 2], 3).size, splat([1, 2]).size, splat([], 3).size, splat([1], 0).size, splat([1], -2).size
p splat(Two.new, 2).size
p splat([1, 2], 0).to_a, splat([1, 2], -1).to_a, splat([]).to_a

e = splat([1, 2], 2)
p e.next, e.next, e.next, e.next
begin
  e.next
rescue StopIteration
  puts "done"
end
grown = [1]
e = splat(grown, 2)
grown << 2
p e.to_a
begin
  splat([1], "x").to_a
rescue TypeError => e
  puts e.message
end
splat([1, 2], 2) { |x| p x }

# a count that may be nil, on a value of unknown type
def rounds(t, n = nil) = t.cycle(n)
t = pick([1, 2], 1)
p rounds(t, 2).to_a, rounds(t).first(3)
p count(t, 2).to_a, count(t).first(3)

# a count converted by to_int
class Count
  def to_int = 2
end
p splat([1, 2], Count.new).to_a, splat([1, 2], Count.new).size, splat([1, 2], 2.9).to_a
splat([1, 2], Count.new) { |x| p x }
{ a: 1 }.cycle(Count.new) { |x| p x }
["x", :a, true, [1]].each do |v|
  splat([1, 2], v) { |x| p x }
rescue TypeError => e
  puts e.message
end

# the size asks the receiver's own, whose error is its own, and an object with none has no size
class Lost
  include Enumerable
  def each = yield(1)
  def size = self.helper_missing()
end
class Unsized
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
begin
  splat(Lost.new, 2).size
rescue NoMethodError => e
  puts e.message
end
p splat(Unsized.new, 2).size, splat(Unsized.new, 2).to_a

# a count is nil only when it is nil, whatever its nil? says
class Sly
  def nil? = true
  def to_int = 2
end
p splat([1, 2], Sly.new).size, splat([1, 2], Sly.new).first(9), splat(Unsized.new, Sly.new).first(9)
