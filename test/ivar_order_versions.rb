# Two or more initialize versions that assign the same ivars in different
# orders: an object lists them in the order ITS initialize assigned them.
# Each section is a class of its own (reopened, class_eval'd, included).

# A repro: a second initialize from class_eval under a condition.
class A_01
  def initialize = (@a = 1; @b = 2)
end
A_01.class_eval { def initialize = (@b = 2; @a = 1) } if ARGV.empty?
p A_01.new.instance_variables

# A second initialize made by a method called later; objects before and after.
class A_02
  def initialize = (@a = 1; @b = 2)
end
def later_02 = A_02.class_eval { def initialize = (@b = 2; @a = 1) }
p A_02.new.instance_variables
later_02
p A_02.new.instance_variables

# initialize redefined by reopening the class body; objects made before and
# after the redefinition, the first alive across it.
def show_03(o_03) = o_03.inspect.gsub(/0x\h+/, "0x")
class A_03
  def initialize
    @a = 1
    @b = 2
  end
end
x_03 = A_03.new
class A_03
  def initialize
    @b = 3
    @a = 4
  end
end
y_03 = A_03.new
p x_03.instance_variables, y_03.instance_variables
puts show_03(x_03), show_03(y_03)

# A class with no initialize of its own: an included module's initialize
# runs only for objects made after the include.
module M_13
  def initialize
    @b = 2
    @a = 1
  end
end
class A_13
  def set_a = (@a = 5)
  def set_b = (@b = 6)
end
x_13 = A_13.new
x_13.set_a
x_13.set_b
A_13.include(M_13)
y_13 = A_13.new
p x_13.instance_variables, y_13.instance_variables

# ||= in two versions with opposite orders.
class A_20
  def initialize
    @a ||= 1
    @b ||= 2
  end
end
x_20 = A_20.new
class A_20
  def initialize
    @b ||= 2
    @a ||= 1
  end
end
y_20 = A_20.new
p x_20.instance_variables, y_20.instance_variables

# Multiple assignment in two versions with opposite orders.
class A_21
  def initialize
    @a, @b = 1, 2
  end
end
x_21 = A_21.new
class A_21
  def initialize
    @b, @a = 2, 1
  end
end
y_21 = A_21.new
p x_21.instance_variables, y_21.instance_variables

# Three versions, an object from each.
class A_41
  def initialize = (@a = 1; @b = 2; @c = 3)
end
x_41 = A_41.new
class A_41
  def initialize = (@c = 3; @a = 1; @b = 2)
end
y_41 = A_41.new
class A_41
  def initialize = (@a = 1; @b = 2; @c = 3)
end
z_41 = A_41.new
p x_41.instance_variables, y_41.instance_variables, z_41.instance_variables

# An included module's initialize, redefined in the module between objects.
module M_51
  def initialize = (@a = 1; @b = 2)
end
class A_51
  include M_51
end
x_51 = A_51.new
module M_51
  def initialize = (@b = 2; @a = 1)
end
y_51 = A_51.new
p x_51.instance_variables, y_51.instance_variables

# The redefinition inside a block called later (a site the record may not
# place).
class A_55
  def initialize = (@a = 1; @b = 2)
end
x_55 = A_55.new
[1].each { A_55.class_eval { def initialize = (@b = 2; @a = 1) } }
y_55 = A_55.new
p x_55.instance_variables, y_55.instance_variables

# Two listings in one statement with the redefinition between them.
class A_56
  def initialize = (@a = 1; @b = 2)
end
def redef_56 = A_56.class_eval { def initialize = (@b = 2; @a = 1) }
p A_56.new.instance_variables, (redef_56; A_56.new.instance_variables)
