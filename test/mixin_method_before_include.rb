# A call of an Enumerable or Comparable method that runs before the class
# includes the module finds no method; one after it does.
class Bag
  def each
    yield 2
    yield 1
  end
end

bag = Bag.new
begin
  bag.sort
rescue NoMethodError => e
  puts e.message
end
begin
  p bag.map { |x| x + 1 }
rescue NoMethodError => e
  puts e.message
end
begin
  p bag.tally
rescue NoMethodError => e
  puts e.message
end
p bag.respond_to?(:sort), bag.respond_to?(:each)

class Bag
  include Enumerable
end

p bag.sort, bag.map { |x| x + 1 }, bag.tally, bag.respond_to?(:sort)

class Ver
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
end

a = Ver.new(1)
b = Ver.new(2)
begin
  p a < b
rescue NoMethodError => e
  puts e.message
end
begin
  p a.clamp(b, b).v
rescue NoMethodError => e
  puts e.message
end
p a.respond_to?(:between?)

class Ver
  include Comparable
end

p a < b, a.clamp(b, b).v, a.between?(a, b), a.respond_to?(:between?)

# through a module, and in a superclass
module Seq
  include Enumerable
end

class Base
  def each = yield(3)
end

class Sub < Base
end

begin
  p Sub.new.first
rescue NoMethodError => e
  puts e.message
end

class Base
  include Seq
end

p Sub.new.first

# method_missing takes the call, a hidden method's too
class Ghost
  def each = yield(4)
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(*) = true
end

p Ghost.new.sort, Ghost.new.first(1)

class Ghost
  include Enumerable
  private :max
end

p Ghost.new.sort, Ghost.new.first(1), Ghost.new.max

# a lambda made before the include and called after it
class Late
  def each = yield(5)
end

late = -> { Late.new.sort }

class Late
  include Enumerable
end

p late.call
