# An included method's parameter holds what a super hands it, beside its default

class Cat; def say = "cat"; end
class Dog; def say = "dog"; end

module Speaks
  def two(a, b = Dog.new) = b.say
  def key(a, b: Dog.new) = b.say
end

class Explicit
  include Speaks
  def two(a, b = nil) = b ? super(a, b) : super(a)
  def key(a, b: nil) = b ? super(a, b: b) : super(a)
end
p Explicit.new.two(1), Explicit.new.two(1, Cat.new)
p Explicit.new.key(1), Explicit.new.key(1, b: Cat.new)
p Explicit.new.method(:two).call(1, Cat.new)

class Bare
  include Speaks
  def two(a, b = Cat.new) = super
end
p Bare.new.two(1), Bare.new.two(1, Dog.new)

class Rest
  include Speaks
  def two(*a) = super
end
p Rest.new.two(1), Rest.new.two(1, Cat.new)

class Forward
  include Speaks
  def two(...) = super
end
p Forward.new.two(1), Forward.new.two(1, Cat.new)

module Relay
  def two(a, b = Cat.new) = super(a, b)
end
class Both
  include Speaks
  include Relay
end
p Both.new.two(1), Both.new.two(1, Dog.new)

class Behind
  prepend Relay
  def two(a, b = Dog.new) = b.say
end
p Behind.new.two(1), Behind.new.two(1, Dog.new)

class Extended
  extend Speaks
  def self.two(a, b = nil) = b ? super(a, b) : super(a)
end
p Extended.two(1), Extended.two(1, Cat.new)

module ExtendedModule
  extend Speaks
  def self.two(a, b = nil) = b ? super(a, b) : super(a)
end
p ExtendedModule.two(1), ExtendedModule.two(1, Cat.new)

class Child < Explicit
  def two(a, b = nil) = b ? super(a, b) : super(a)
end
p Child.new.two(1), Child.new.two(1, Cat.new)

class RestAndKeys
  include Speaks
  def two(*a, **k) = super
  def key(*a, **k, &blk) = super
end
p RestAndKeys.new.two(1), RestAndKeys.new.two(1, Cat.new)
p RestAndKeys.new.key(1), RestAndKeys.new.key(1, b: Cat.new)

module Ordered
  def pick(a, y: Dog.new, x: Dog.new) = [a, x.say, y.say]
  def opts(a, h = { x: Dog.new }) = h.values.map(&:say)
end
class Swapped
  include Ordered
  def pick(a, x: Cat.new, y: Dog.new) = super
  def opts(a, x: Cat.new) = super
end
p Swapped.new.pick(1), Swapped.new.pick(1, y: Cat.new), Swapped.new.opts(1)
