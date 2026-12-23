# Comparable's `<` calls a `<=>` of the program's with the class
class Maker
  include Comparable
  def <=>(o) = (@got = o.new("x"); -1)
  def got = @got
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
m = Maker.new
p(m < Forest)
p m.got.n
