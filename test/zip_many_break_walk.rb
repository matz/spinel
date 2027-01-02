# spinel: gc-stress
# zip(a, b) { } reads an Enumerator or an endless Range no further than a block that breaks or returns
counting = Enumerator.new { |y| i = 0; loop { y << (i += 1); raise "read on" if i > 100 } }
p counting.zip([1, 2], [3]) { |x| break x if x[0] > 3 }
p counting.zip([1, 2], %w[a b c d e], [nil]) { |a, b, c, d| break [a, b, c, d] if a > 3 }
p((1..).zip([1], [2]) { |a, b, c| break [a, b, c] if a > 1 })
p(("a"..).zip([1], [2]) { |x| break x })
p counting.zip([1, 2], [3]) { break [_1, _2, _3] if _1 > 1 }

p [1, 2].each.zip([3, 4], [5]) { |x| p x; break :left if x[0] > 5 }
def returned(e)
  e.zip([1], [2]) { |x| return x }
end
p returned([9].each), returned([].each)

# the receiver and the arguments run in order, and each once
def source = (puts "source"; [1, 2].each)
def first = (puts "first"; [3])
def second = (puts "second"; [4])
p source.zip(first, second) { |x| break x }

# a step of several values is one Array
class Steps
  def each = (yield 1, 2; yield 3)
end
Steps.new.to_enum.zip([7], [8]) { |x| p x; break if x[0] == 3 }

# other arguments
p [1, 2].each.zip(3..4, [5]) { |x| break x }
p [1, 2].each.zip({ a: 1 }, [5]) { |x| break x }

# a splat
def splat(e, *a) = e.zip(*a) { |x| break x if x.is_a?(Array) && x[0] > 3 }
p splat(counting, [1], [2]), splat(counting, [1]), splat(counting, [1], [2], [3, 4, 5, 6])
p splat([1, 9].each, [1], [2]), splat([1, 9].each, 3..4, [2]), splat([1].each)
