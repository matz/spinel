# The initializer can be different for every receiver of self.new(...).
# Other classes' calls to new do not supply slots for this wrapper.
class Wrap
  def self.new(...) = super
end
class Pair < Wrap
  def initialize(a, b:, c:) = p [a, b, c]
end
class List < Wrap
  def initialize(x = 0, *r, last, k:) = p [x, r, last, k]
end
Pair.new("hi", c: 2, b: 3.5)
List.new("hi", k: 2)
List.new(1, 2, 3, k: 4)
p Wrap.new.class
begin
  Wrap.new(1)
rescue ArgumentError => e
  p e.message
end

class Empty
  def self.new(*a, **k) = super(*a, **k)
end
p Empty.new.class
begin
  Empty.new(a: 1, b: 2)
rescue ArgumentError => e
  p e.message
end

class Forward
  def self.new(...) = super(...)
end
class WithBlock < Forward
  def initialize(value) = yield(value)
end
p WithBlock.new(5) { |x| p x }.class

class Effects
  def self.new
    super((p :argument; 1), &(p :block; proc {}))
  end
end
class EffectsChild < Effects
end
begin
  EffectsChild.new
rescue ArgumentError => e
  p e.message
end

class Item
  def text = :hi
end
class Container
  def self.new(...) = super
  def initialize(items) = p items.first.text
end
Container.new([Item.new])

class Default
  def self.new(...) = super
  def label = :label
  def initialize(x = label, y: 3) = yield(x, y)
end
Default.new(y: 4) { |x, y| p [x, y] }

class Ordered
  def self.new
    super((p :argument; 2), &(p :block; proc { |n, x, y| p [n, x, y] }))
  end
  def label
    p :default
    :label
  end
  def initialize(n, x = label, y = 0)
    yield(n, x, y)
  end
end
Ordered.new
