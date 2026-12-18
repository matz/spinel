Point = Struct.new(:x)
def build(klass)
  klass.saved(2).x
end

begin
  p build(Point)
rescue NoMethodError
  p :missing
end

class << Point
  alias saved []
  def [](x) = saved(x + 10)
end
klass = Point
p klass.saved(3).x
p build(Point)

Entry = Data.define(:x)
class << Entry
  alias_method :saved, :[]
  def new(x) = :custom
end
class Factory
  def self.saved(x) = Point.new(x + 5)
end
def read(klass)
  klass.saved(3).x + 1
end
p read(Entry)
p read(Factory)
p read(Point)

def pick
  puts :receiver
  Entry
end
def argument
  puts :argument
  4
end
p pick.saved(argument).x
p klass.saved(klass.saved(5).x + 1).x

Price = Data.define(:amount)
class << Price
  alias from []
end
class Price
  def initialize(amount:) = super(amount: amount * 2)
end
def cost(klass) = klass.from(2).amount
p cost(Price)
