# `obj.each.with_object(memo)` where the program defines its own each that
# answers an Enumerator without a block: with_object walks that Enumerator,
# whether or not the receiver has an each_with_object of its own.
class Items
  def each
    return enum_for(:each) unless block_given?
    yield 1
    yield 2
  end
end
p Items.new.each.with_object([]) { |x, a| a << x }
p Items.new.each.each_with_object([]) { |x, a| a << x * 2 }
p [1, 2].each.with_object([]) { |x, a| a << x + 1 }
p({a: 1}.each.with_object({}) { |(k, v), h| h[v] = k })
p (1..3).each.with_object([]) { |x, a| a.unshift(x) }
class Bag
  include Enumerable
  def each(&b) = [7, 8].each(&b)
end
p Bag.new.each.with_object([]) { |x, a| a << x }
