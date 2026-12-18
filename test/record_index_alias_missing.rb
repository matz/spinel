Row = Struct.new(:x)
def build = Row.saved(3).x
begin
  p build
rescue NoMethodError => e
  p [e.name, e.args, e.receiver]
end
def operands
  puts :operands
  [1, 2]
end
def spread = Row.saved(*operands, x: 4)
begin
  spread
rescue NoMethodError => e
  p e.args
end
class << Row
  alias_method :saved, :[]
end
p build
