# A blockless Enumerable walk on an object has the object's own size: nil for
# a class that has none, a Struct's count of members.
class Bag
  include Enumerable
  def initialize(*items) = @items = items
  def each(&b)
    @items.each(&b)
    self
  end
end
class Steps
  include Enumerable
  def each
    yield 1
    yield 2
    :done
  end
end
class SubSteps < Steps
end
Pair = Struct.new(:a, :b)
class SubPair < Pair
end

bag = Bag.new(3, 1, 2)
p bag.each_entry.size, bag.reverse_each.size, bag.each_with_object([]).size, bag.map.size
p Steps.new.each_entry.size, Steps.new.reverse_each.size, Steps.new.each_with_object([]).size
p SubSteps.new.each_entry.size

pair = Pair.new(1, 2)
p pair.each_entry.size, pair.reverse_each.size, pair.each_with_object([]).size, pair.map.size, pair.select.size
p SubPair.new(1, 2).map.size

[bag, pair, [1, 2, 3], {a: 1}].each do |x|
  p [x.each_entry.size, x.reverse_each.size, x.each_with_object([]).size, x.map.size]
end

e = bag.each_entry
p e.size, e.to_a, e.next, e.with_index.size, e.with_index.to_a
p bag.reverse_each.to_a, bag.reverse_each.first(2)
p bag.each_with_object([]).to_a

p [1, 2].each_entry.size, (1..4).each_entry.size, {a: 1}.reverse_each.size

# a size from a builtin superclass counts too
class Twice < Array
  def each
    yield 1
    yield 2
    self
  end
end
p Twice.new([5, 6]).each_entry.size, Twice.new([5, 6]).each_with_object([]).size

# no size: a method_missing that takes another name, a builtin superclass
# without one; and a size that is an alias of a builtin's method
class Foos
  include Enumerable
  def each; yield 1; yield 2; end
  def method_missing(name, *args) = name == :foo ? 1 : super
  def respond_to_missing?(name, all = false) = name == :foo
end
class Units < Numeric
  include Enumerable
  def each; yield 1; yield 2; end
end
class Counts
  include Enumerable
  def each; yield 1; yield 2; end
  alias size count
end
p Foos.new.map.size, Foos.new.each_entry.size, Units.new.map.size, Units.new.each_entry.size
p Counts.new.each_entry.size, Counts.new.reverse_each.size, Counts.new.each_with_object([]).size
p pair.find_index.size, pair.find_index.with_object([]).size
[Foos.new, Units.new, pair].each { |x| p x.map.size }
[Units.new, Counts.new, pair].each { |x| p [x.each_entry.size, x.reverse_each.size] }

# the alias of another module is no size of a class that does not take the
# module in; one it takes in by include, prepend or a parent is
module Other
  include Enumerable
  alias size count
end
module Outer
  include Other
end
class Uses
  include Outer
  def each; yield 1; yield 2; end
end
class Under < Uses; end
class Front
  prepend Other
  def each; yield 1; yield 2; end
end
p Steps.new.each_entry.size, Steps.new.reverse_each.size
p Uses.new.each_entry.size, Under.new.reverse_each.size, Front.new.each_entry.size

# and a builtin superclass above a parent of the program's
class Thrice < Twice; end
p Thrice.new([5, 6]).each_entry.size, Thrice.new([5, 6]).each_with_object([]).size
[Thrice.new([5, 6]), Under.new, Steps.new].each { |x| p x.reverse_each.size }

# a class that hands its calls on to an Array has the Array's size
class Proxy
  include Enumerable
  def initialize(a) = @a = a
  def each(&b) = @a.each(&b)
  def method_missing(name, *args) = @a.respond_to?(name) ? @a.public_send(name, *args) : super
  def respond_to_missing?(name, all = false) = @a.respond_to?(name) || super
end
[Proxy.new([1, 2]), Steps.new].each { |x| p [x.each_entry.size, x.reverse_each.size, x.each_with_object([]).size] }
