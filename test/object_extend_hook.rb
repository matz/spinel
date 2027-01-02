# obj.extend(Mod) of a module with a self.extended runs the hook, and `x = C.new.extend(Mod)` extends the new object.
module Priced
  def self.extended(o)
    super
    o.price = 10
    puts "extended #{o.label}"
  end
  attr_accessor :price
  def dear? = price > 9
end

class Item
  attr_reader :label
  def initialize(label = "item") = @label = label
end

a = Item.new
p a.extend(Priced).equal?(a)
p a.price, a.dear?, a.is_a?(Priced)
a.price = 1
a.extend(Priced)
p a.price

b = Item.new("b").extend(Priced)
b.price += 5
p b.price, b.label, a.price

K = Item.new("k").extend(Priced)
p K.price

# the value of a method, in an instance variable, in a block and as a part of an expression
def make(l) = Item.new(l).extend(Priced)
p make("m").price, make("n").dear?

def make2(l)
  i = Item.new(l)
  i.extend(Priced)
end
p make2("q").price, make2("r").class

class Shop
  def initialize
    @i = Item.new("s").extend(Priced)
    @j = Item.new("t")
    @j.extend(Priced)
  end

  def cost = @i.price + @j.price
end
p Shop.new.cost

xs = %w[x y].map { |l| Item.new(l).extend(Priced) }
p xs.sum(&:price)
p [Item.new("z").extend(Priced), Item.new].map(&:label)

def maybe(f) = f ? Item.new("yes").extend(Priced) : Item.new("no")
p maybe(true).price, maybe(false).respond_to?(:price), maybe(true).respond_to?(:price)

# several modules, without a hook
module One; def one = "one"; end
module Two; def two = one + " two"; end
c = Item.new.extend(One, Two)
p c.two, c.label, c.is_a?(One)

# a hook in `class << self`, which keeps the objects, and a private one
module Registry
  class << self
    def extended(o)
      o.instance_variable_set(:@log, [])
      (@all ||= []) << o
    end
    def all = @all
  end
  def log(m) = (@log << m; self)
  def logs = @log
end
w = Item.new
w.extend(Registry)
p w.log("x").log("y").logs, Registry.all.size, Registry.all.first.equal?(w)

module Quiet
  def self.extended(o) = puts("quiet")
  private_class_method :extended
  def q = 1
end
p Item.new.extend(Quiet).q

# a class with an `extend` of its own keeps it
class Mine
  def extend(m) = "mine #{m}"
end
p Mine.new.extend(Priced)
