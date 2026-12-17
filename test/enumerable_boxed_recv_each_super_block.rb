# Enumerable methods on a receiver that may also hold another value, whose
# class each runs through a super with a block (a prepended module or a
# subclass), run the block the super is given.
module L
  def each = super { |x| yield x * 10 }
end
class K
  include Enumerable
  def each
    yield 1
    yield 2
  end
  prepend L
end
k = K.new
k = [1] if ARGV.size > 99
p k.map { |x| x + 1 }
p k.select { |x| x > 15 }
p k.reject { |x| x > 15 }
p k.inject(0) { |s, x| s + x }
p k.sort_by { |x| -x }
p k.each_with_object([]) { |x, a| a << x }
p k.find { |x| x > 15 }
p k.count { |x| x > 5 }
p k.flat_map { |x| [x, x] }
p k.to_a, k.first, k.min, k.sum
class B
  include Enumerable
  def each
    yield 3
  end
end
class C < B
  def each = super { |x| yield x + 100 }
end
c = C.new
c = "s" if ARGV.size > 99
p c.map { |x| x * 2 }
p c.each_with_index.map { |x, i| [x, i] }
