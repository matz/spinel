# a lambda's === calls it with the class, which it builds
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
pr = ->(k) { k.new("x").n }
p(pr === Forest)
