# A slot written a Bag on one arm of a conditional and an Array on the other
# is boxed. A push of another kind of element widens the Array where the
# program also defines `<<`, as it does where no class defines one.
class Bag
  def initialize = @n = 0

  def <<(v)
    @n += 1
    self
  end

  def n = @n
end

class Ternary
  attr_reader :x

  def initialize(k) = @x = k ? Bag.new : [1]
  def add(v) = @x << v
end

class IfElse
  attr_reader :x

  def initialize(k)
    @x = if k then Bag.new else [1.5] end
  end

  def add(v) = @x << v
end

class Case
  attr_reader :x

  def initialize(k)
    @x = case k when true then Bag.new else [1] end
  end

  def add(v) = @x << v
end

class OrArm
  attr_reader :x

  def initialize(k) = @x = (k && Bag.new) || [1]
  def add(v) = @x << v
end

class WithInt
  attr_reader :x

  def initialize(k) = @x = k ? 5 : [1]
  def add(v) = @x << v
end

def local(k, v)
  x = k ? Bag.new : [1]
  x << v
  x
end

[Ternary, IfElse, Case, OrArm].each do |c|
  a = c.new(false)
  a.add("s")
  p a.x
  b = c.new(true)
  b.add("s")
  p b.x.n
end
w = WithInt.new(false)
w.add("s")
p w.x
p WithInt.new(true).add(1)
p local(false, "s"), local(true, "s").n
