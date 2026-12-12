# The order of a class whose initialize calls super, a hook or a block, and
# the define_method forms of initialize.

# Assignments around super in two versions of the subclass's initialize.
class P_18
  def initialize = (@p = 1)
end
class C_18 < P_18
  def initialize
    @before = 0
    super
    @after = 2
  end
end
x_18 = C_18.new
class C_18
  def initialize
    super
    @after = 2
    @before = 0
  end
end
y_18 = C_18.new
p x_18.instance_variables, y_18.instance_variables

# A listing through a receiver typed as the parent, the subclass's
# initialize redefined.
class P_27
  def initialize = (@p = 1; @q = 2)
  def list = instance_variables
end
class C_27 < P_27
  def initialize = (@c = 0; super)
end
def lister_27(o_27) = o_27.instance_variables
a = C_27.new
class C_27
  def initialize = (super; @c = 0)
end
b = C_27.new
p a.list, b.list, lister_27(a), lister_27(b), [P_27.new, b].map(&:instance_variables)

# instance_variables read inside each version of initialize, mid-way.
class A_57
  def initialize
    @a = 1
    p instance_variables
    @b = 2
  end
end
A_57.new
class A_57
  def initialize
    @b = 2
    p instance_variables
    @a = 1
  end
end
p A_57.new.instance_variables

# Two versions in a class with a pointer layout (an Array ivar, a subclass).
class A_73
  def initialize = (@a = [1]; @b = 2)
end
class B_73 < A_73
end
x_73 = A_73.new
class A_73
  def initialize = (@b = 2; @a = [1])
end
y_73 = A_73.new
z_73 = B_73.new
p x_73.instance_variables, y_73.instance_variables, z_73.instance_variables

# One initialize; a hook before the writes that a subclass overrides to
# write @b first. P lists [:@a, :@b], C [:@b, :@a].
class P_76
  def hook = nil
  def initialize
    hook
    @a = 1
    @b = 2
  end
end
class C_76 < P_76
  def hook = (@b = 0)
end
p P_76.new.instance_variables, C_76.new.instance_variables

# define_method(:initialize) under a condition, beside a def.
class A_48
  def initialize = (@a = 1; @b = 2)
  if ARGV.empty?
    define_method(:initialize) { @b = 2; @a = 1 }
  end
end
p A_48.new.instance_variables

# define_method(:initialize) in a reopened class body, after a def.
class A_68
  def initialize
    @a = 1
    @b = 2
  end
end
x_68 = A_68.new
class A_68
  define_method(:initialize) do
    @b = 2
    @a = 1
  end
end
p x_68.instance_variables, A_68.new.instance_variables

# define_method(:initialize) the only version, in a class body; a helper
# names @b first so the layout differs from the block's order.
class A_09
  def b = @b
  define_method(:initialize) do
    @a = 1
    @b = 2
  end
end
p A_09.new.instance_variables
puts A_09.new.inspect.gsub(/0x\h+/, "0x")
