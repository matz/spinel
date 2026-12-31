# A Method object asked for by a String name, `K.method("m")`, is the one its Symbol gives.
class Item
  attr_reader :size
  def initialize(size = 0) = @size = size
  def grow(by) = @size + by
  def self.make(size) = new(size * 2)
  def self.maker = method("make")
  def self.+(other) = other
end

p Item.method("make").call(3).size
p Item.method("new").call(4).size
p Item.public_method("make").call(5).size
p Item.maker.call(6).size
p [1, 2].map(&Item.method("make")).map(&:size)
p Item.method("+").call(7)

klass = Item
made = klass.method("make")
p made.name, made.arity, made.call(8).size
p Item.instance_method("grow").bind(Item.new(1)).call(2)
p Item.new(3).method("grow").call(4)

def top(x) = x + 1
p method("top").call(1)

# a `method` of the program's own takes the String itself
class Request
  attr_reader :method
  def initialize = @method = "GET"
end
p Request.new.method, Item.method("make").call(1).size

# a Kernel function's
show = method("puts")
show.call(show.name.inspect)
p method("Integer").call("12"), Math.method("sqrt").call(16)
