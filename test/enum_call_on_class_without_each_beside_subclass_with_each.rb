# An Enumerable method on an instance of a class with no each raises
# NoMethodError for each, also when a subclass with an each is made.
class Bag
  include Enumerable
end
class Unused < Bag
  def each
    yield 1
    yield 2
  end
end
p Unused.new.to_a
p Unused.new.map { |x| x * 2 }
p Unused.new.first
p Unused.new.zip([3, 4])
def t
  yield
rescue NoMethodError => e
  p [e.message, e.name, e.args]
end
t { Bag.new.to_a }
t { Bag.new.map { |x| x } }
t { Bag.new.first }
t { Bag.new.zip([1]) }
t { Bag.new.sort }
t { Bag.new.include?(1) }
p Bag.new.map.class
b = ARGV.size > 99 ? Unused.new : Bag.new
t { b.to_a }
u = ARGV.size > 99 ? Bag.new : Unused.new
p u.to_a
