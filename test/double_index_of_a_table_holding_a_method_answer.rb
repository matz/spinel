# `@a[0][j]` where @a holds a Method and the answer of one of the
# program's methods, which is a String: the read is the String's
# character, not a dispatch table entry's Integer.
class Call
  def ga(j) = @a[0][j]
  def initialize
    @s = 1
    @a = [nil, method(:sq)]
    @a[0] = rot(@s)
  end
  def sq(x) = x * x
  def step = @s = rot(@s)
  def rot(x) = x.is_a?(Integer) ? x.to_s : x.size
end
p Call.new.ga(0)

class T
  def initialize
    @t = [nil, nil]
    @t[0] = mk
    @t[1] = method(:sq)
  end
  def mk = method(:cube)
  def sq(x) = x * x
  def cube(x) = x * x * x
  def g(i, j) = @t[i][j]
end
t = T.new
p t.g(0, 3), t.g(1, 4)
class U
  def initialize
    @a = [nil, method(:sq)]
    @a[0] = self.rot(1)
    @b = [nil, method(:sq)]
    @b[0] = U.new_name
  end
  def self.new_name = "xy"
  def sq(x) = x * x
  def rot(x) = x.is_a?(Integer) ? x.to_s : x.size
  def ga(j) = @a[0][j]
  def gb(j) = @b[0][j]
end
p U.new.ga(0), U.new.gb(1)
