Row = Struct.new(:x)
class << Row
  alias saved []
  def [](x) = new(x)
end

class Integer
  def saved(n) = self + n
end

def read(value)
  puts :string if value.is_a?(String)
  value&.saved(3)
end
p read(4)
p read(Row)

def build(klass)
  klass&.saved(klass = 4)
end
p build(nil), build(Row)
