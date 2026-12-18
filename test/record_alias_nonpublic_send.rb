def build(klass, n) = klass.send(:saved, n)
def check(klass)
  p klass.public_send(:saved, 7)
rescue NoMethodError => e
  p e.name
end

def nested(klass)
  p klass.send(:public_send, :saved, 8)
rescue NoMethodError => e
  p e.name
end

Row = Struct.new(:value)
class << Row
  private :[]
  alias saved []
end
p build(Row, 1)
class << Row
  public :[]
  alias_method :saved, :[]
  def [](n) = n + 10
end
p build(Row, 2)
p Row.__send__(:saved, 3)
check(Row)

Entry = Data.define(:value)
class << Entry
  def method_missing(name, *args) = [name, args]
  alias saved []
end
def operand
  p :operand
  9
end
def direct = Entry.saved(operand)
p direct
nested(Entry)
class << Entry
  private :saved
  alias saved []
end
p direct
p build(Entry, 4)
check(Entry)
nested(Row)
nested(Entry)

Point = Struct.new(:value)
class << Point
  protected :[]
  alias saved []
  def method_missing(name, *args) = [name, args]
end
p build(Point, 5)
check(Point)
