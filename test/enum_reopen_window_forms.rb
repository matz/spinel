# each_slice, each_cons and each_entry of a reopened Enumerable, without a
# block: the value is the method's, and a call on it is that value's.
Pair = Struct.new(:a, :b)

p [3, 1].each_entry.each { |x| p x }
p Pair.new(4, 3).each_entry.to_a

module Enumerable
  def each_slice(n) = [:slice, n]
  def each_cons(n)
    return to_enum(:each_cons, n) unless block_given?
    each { |x| yield [n, x] }
    :done
  end
  def each_entry(&b) = b ? :block : [:entry]
  def size = :size
  def next = :next
end

[[3, 1], [1, 2].each].each { |x| p x.each_slice(2) }
p [3, 1].each_slice(2), {a: 1}.each_slice(2), (1..2).each_slice(2), [1].each.each_slice(2)
p [3, 1].each_slice(2).each { |x| p x }
p({a: 1}.each_slice(2).each { |x| p x })
p (1..2).each_slice(2).map { |x| x.to_s }
p [3, 1].each_cons(2).to_a
p [3, 1].each_entry.each { |x| p x }
p (1..2).each_entry, Pair.new(4, 3).each_entry, [3, 1].each_entry { |x| p x }

# Enumerator's own size and next
p [1, 2, 3].each_with_index.size, [1, 2, 3].map.next
