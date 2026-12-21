# a constant may hold a lambda, whose === calls it with the class
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
puts Forest.new(3).n
HANDLER = ->(k) { k.new("x").n }
puts(HANDLER === Forest)
