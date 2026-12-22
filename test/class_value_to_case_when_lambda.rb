# `case Forest when ->(k) { ... }` calls the lambda with the class
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
case Forest
when ->(k) { p k.new("x").n } then p :hit
end
