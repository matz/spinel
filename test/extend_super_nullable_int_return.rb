module Adder
  def bump(n) = super + n
end
class Base
  def bump(n) = (n * 10 unless ARGV.size > 99)
end
b = Base.new
p b.bump(3)
b.extend(Adder)
p b.bump(3)
c = Base.new
def c.bump(n) = (super || 0) + 1
p c.bump(2)
d = Base.new
p d.bump(4)
class Base
  def none(n) = (n if ARGV.size > 99)
end
e = Base.new
e.extend(Module.new { def none(n) = super.inspect.size })
p e.none(1)
