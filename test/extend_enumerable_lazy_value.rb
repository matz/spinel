# A class that extends Enumerable: its Lazy kept as a value, and its Enumerators' inspect.
class Three
  extend Enumerable
  def self.each
    yield 3
    yield 1
    yield 2
    self
  end
  def self.kept = lazy
  def kept = self.class.lazy
end

p Three.lazy
p Three.kept, Three.new.kept
p Three.kept.map { |x| x * 2 }.to_a

class Holder
  attr_reader :l
  def initialize = @l = Three.lazy.select { |x| x > 1 }
end
h = Holder.new
p h.l, h.l.first(1), h.l.to_a

p Three.map, Three.each_slice(2), Three.each_with_index

# a subclass and a module name themselves, by an inspect of their own too
class Sub < Three; end
p Sub.lazy, Sub.each_entry
module Named
  class << self
    include Enumerable
    def each = yield(4)
    def inspect = "Named!"
  end
end
p Named.lazy, Named.each_cons(1)
p Named.lazy.map { |x| x + 1 }.to_a

# a private inspect of the class's own names it too
class Quiet
  extend Enumerable
  def self.each
    yield 1
    yield 2
  end
  def self.inspect = "Quiet!"
  private_class_method :inspect
end
p Quiet.map, Quiet.each_slice(2), Quiet.lazy

# a constant of the class's own, named like the class or the module it is in, is not the class
class Twin
  extend Enumerable
  def self.each
    yield 1
    yield 2
  end
  class Twin
    def self.each = yield(:inner)
  end
end
p Twin.map, Twin.lazy, Twin.map { |x| x }, Twin.each_slice(2).to_a, Twin.each_entry { }.equal?(Twin)
module Out
  class In
    extend Enumerable
    def self.each = yield(5)
    module Out; end
  end
end
p Out::In.to_a, Out::In.lazy

# a class written from the root
class ::Rooted
  extend Enumerable
  def self.each
    yield 1
    yield 2
  end
  class Rooted
  end
end
p Rooted.map { |x| x + 1 }, Rooted.each_entry { }.equal?(Rooted)
