# The same as array_wrap_to_ary_returns_same_array.rb in a program whose own
# classes define to_ary and to_a, so the calls dispatch on the receiver's
# class, and that has an Array subclass: an Array's to_ary and to_a answer
# that Array, an Array subclass's to_ary answers it and its to_a a new Array.
class Array
  def self.wrap(object)
    if object.nil?
      []
    elsif object.respond_to?(:to_ary)
      object.to_ary || [object]
    else
      [object]
    end
  end
end

class Pair
  def initialize(a, b)
    @a = a
    @b = b
  end

  def to_ary = [@a, @b]
end

class Bag
  def initialize = (@items = [9])
  def to_a = @items
end

class List < Array; end

def as_list(o) = o.to_a
def as_ary(o) = o.to_ary

strs = %w(foo bar)
ints = [1, 2]
list = List.new([3, 4])
p Array.wrap(strs).equal?(strs), Array.wrap(ints).equal?(ints), Array.wrap(Pair.new(1, 2))
p Array.wrap(list).equal?(list), Array.wrap(list).class
p as_list(strs).equal?(strs), as_list(ints).equal?(ints), as_list(Bag.new), as_list(nil), as_list(1..3)
p as_list(list).equal?(list), as_list(list).class, as_list(list)
p as_ary(strs).equal?(strs), as_ary(list).equal?(list), as_ary(Pair.new(:a, :b))
