Item = Struct.new(:value)
class << Item
  def method_missing(name, *args) = :early
end
item = Item
p item.saved(5)
class << Item
  alias saved []
end
p item.saved(5).value

Count = Struct.new(:value)
def count(klass)
  klass.sqrt(3).value
end
class << Count
  alias sqrt []
  def [](n) = new(n + 1)
end
p count(Count)
