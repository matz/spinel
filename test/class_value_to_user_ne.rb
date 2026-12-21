# `!=` calls a `==` of the program's, which may keep and build the class
class Maker
  def ==(o) = (@got = o.new("x"); false)
  def got = @got
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
m = Maker.new
p(m != Forest)
p m.got.n
