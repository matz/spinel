# `x.lazy.map { }.first`, x an Array, a Range, a Hash, an object or a Lazy, in a program that holds a Lazy as a value.
class Coll
  include Enumerable
  def each = (yield 1; yield 2; self)
end
def held(x) = x.lazy.map { |v| v + 1 }
def first(x) = x.lazy.map { |v| v }.first(5)
p first(Coll.new), first([1]), first(3..4), first({ a: 1 }), first([7].each)
p first(held([2])), first(held(Coll.new)), held([1]).to_a

# only as far as it is asked, from an endless one too
seen = []
src = (1..).lazy.map { |v| seen << v; v * 2 }
x = [[5, 6], src, 1..9][1 + ARGV.size]
p x.lazy.select { |v| v % 4 == 0 }.first(2), seen
p x.lazy.map { |v| v + 1 }.first
y = [[5, 6], src][ARGV.size]
p y.lazy.map { |v| v + 1 }.to_a, y.lazy.include?(6), y.lazy.first, y.lazy.to_a

# pairs, each with a break, a chain with no stage, and other stages
def pairs(x) = x.lazy.map { |a, b| [a, b] }.to_a
p pairs({ a: 1 }), pairs([[1, 2]]), pairs([[3, 4]].lazy), pairs([1].each_with_index), pairs([9].lazy.with_index)
def walk(x) = x.lazy.map { |v| v }.each { |v| p v; break :out if v == 2 }
p walk([1, 2, 3]), walk([1].lazy), walk(2..4)
z = [[1, 2], 1..3][ARGV.size]
p z.lazy.map { |v| v * 2 }.to_a
z.lazy.each { |v| p v }
def stages(x) = [x.lazy.reject(&:nil?).to_a.size, x.lazy.take(1).to_a, x.lazy.zip([7]).first(1)]
p stages([1, nil]), stages([1, nil].lazy)

# what has no lazy
[nil, 3, "s", Coll].each do |v|
  first(v)
rescue NoMethodError => e
  puts e.message
end
