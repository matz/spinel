# `Name.new(...)` for a class with no initialize anywhere above it: the
# call was refused ("unsupported expression: ForwardingArgumentsNode"),
# where a bare `new(...)` in the same method compiled.

class Service
  def self.call(...) = Service.new(...).call
  def call = :base
end
class Greet < Service
  def initialize(name, loud: false, &wrap)
    @name = name
    @loud = loud
    @wrap = wrap
  end
  def self.call(...) = Greet.new(...).call
  def call
    s = @loud ? @name.upcase : @name
    @wrap ? @wrap.call(s) : s
  end
end
p Service.call
p Greet.call("ann")
p Greet.call("bob", loud: true) { |s| s + "!" }

# reached through a class held as a value
KINDS = { "service" => Service }
p KINDS["service"].call

# an instance method, and a name with a path
module Shop
  class Cart
    def size = 0
  end
end
class Maker
  def cart(...) = Shop::Cart.new(...)
end
p Maker.new.cart.size

# what the caller passes is still counted
def refused
  yield
rescue ArgumentError => e
  puts e.message
end
refused { Service.call(1) }
refused { Service.call(1, 2) }
refused { Maker.new.cart(1) }
refused { Service.call(k: 1) }

# an empty keyword splat passes nothing, and a block is ignored
none = {}
p Service.call(**none)
p Service.call { 1 }

# a class nothing calls it on
class Idle
  def self.build(...) = Idle.new(...)
end
p Idle.respond_to?(:build)

# a subclass of a class of Ruby's own takes what that one does
class Names < Array
  def self.of(...) = Names.new(...)
end
p Names.of(2, "x")
class Oops < StandardError
  def self.with(...) = Oops.new(...)
end
p Oops.with("no").message

# through a second `...`, which the block and the keywords come by
class Table < Hash
  def self.make(...) = new(...)
  def self.outer(...) = make(...)
end
class Chain
  def table(...) = Table.new(...)
  def near(...) = table(...)
  def far(...) = near(...)
  def names(...) = Names.new(...)
  def listed(...) = names(...)
  def cart(...) = Shop::Cart.new(...)
  def carted(...) = cart(...)
end
p Table.outer { |_h, k| k }[:a]
p Chain.new.near { |_h, _k| 42 }[:x]
p Chain.new.far { |_h, k| k }[:y]
p Chain.new.listed(3) { |i| i * i }
p Chain.new.carted.size
refused { Chain.new.carted(k: 1) }
refused { Chain.new.carted(1, k: 1) }
