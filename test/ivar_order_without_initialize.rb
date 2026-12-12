# Objects made without initialize (allocate) list in the order a method
# assigns; the classes the program does not allocate keep initialize's order.

# An object made by allocate runs no initialize: its order is the order a
# method assigns.
class A_30
  def initialize = (@a = 1; @b = 2)
  def fill = (@b = 5; @a = 6)
end
x_30 = A_30.allocate
p x_30.instance_variables
x_30.fill
p x_30.instance_variables, A_30.new.instance_variables

# allocate on the listed class itself: an allocated object gets its ivars
# from a setter in another order; new ones keep initialize's.
class A_61
  def initialize = (@a = 1; @b = 2)
  def set(a, b)
    @b = b
    @a = a
  end
end
z_61 = A_61.allocate
z_61.set(1, 2)
p z_61.instance_variables, A_61.new.instance_variables
puts z_61.inspect.gsub(/0x\h+/, "0x")

# One initialize, every ivar assigned in it, unconditionally; a method named
# before it reads @b first. An allocate of an UNRELATED class anywhere in the
# program (even in a dead branch) must not change A's order.
class A_31
  def b = @b
  def initialize
    @a = 1
    @b = 2
  end
end
class Other_31
end
p A_31.new.instance_variables
Other_31.allocate if ARGV.size > 3

# As the section above, with a Marshal.load in the program in place of allocate.
class A_32
  def b = @b
  def initialize
    @a = 1
    @b = 2
  end
end
p A_32.new.instance_variables
p Marshal.load(Marshal.dump([1, 2]))

# allocate on a subclass only; the parent's objects keep initialize's order
# even though a helper names @b first.
class P_80
  def b = @b
  def initialize = (@a = 1; @b = 2)
end
class C_80 < P_80
  def fill = (@b = 1; @a = 2)
end
c = C_80.allocate
c.fill
p P_80.new.instance_variables, c.instance_variables
