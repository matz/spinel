# An attribute's `&&=` hands its value to the writer the program defines:
# a nil there is the writer's parameter's nil, and so is a `||=`'s.
class C
  def initialize = @n = 5
  def n = @n
  def n=(v)
    @n = v
  end
end
c = C.new
c.n &&= nil
p c.n
d = C.new
d.n = 7
p d.n + 1
class F
  def initialize = @f = nil
  def f = @f
  def f=(v)
    @f = v
  end
end
e = F.new
e.f ||= (ARGV.size > 9 ? 1.5 : nil)
p e.f
e.f = 2.5
p e.f * 2
