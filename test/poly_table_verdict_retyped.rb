# A local stored into two dispatch tables, whose entry's return type
# settles only after the first table is checked: the first table's read
# answers what the entry answers (a String), not an Integer.

# The entry is a method whose return a later round boxes again.
class Rot
  def initialize
    @s = 1
    @a = [nil]
    @b = [nil]
    e = method(:rot)
    @a[0] = e
    @b[0] = e
  end

  def step = @s = rot(@s)

  def ga(j)
    v = @a[0][j]
    v
  end

  def gb(j) = @b[0][j]

  def rot(x) = x.is_a?(Integer) ? x.to_s : x.size
end

t = Rot.new
t.step
p t.ga(3)

# The entry is a call's answer, typed after the first table was checked.
class Call
  def initialize
    @s = 1
    @a = [nil, method(:sq)]
    @b = [nil, method(:sq)]
    e = rot(@s)
    @a[0] = e
    @b[0] = e
  end

  def ga(j)
    v = @a[0][j]
    v
  end

  def sq(x) = x * x
  def step = @s = rot(@s)
  def gb(j) = @b[0][j]
  def rot(x) = x.is_a?(Integer) ? x.to_s : x.size
end

u = Call.new
u.step
p u.ga(0)
