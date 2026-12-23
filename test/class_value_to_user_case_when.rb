# `case Forest when m` calls m.===(Forest), a method of the program's
class Maker
  def ===(o) = (@got = o.new("x"); true)
  def got = @got
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
m = Maker.new
case Forest
when m then p :hit
end
p m.got.n
