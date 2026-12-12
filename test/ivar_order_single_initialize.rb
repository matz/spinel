# One initialize: its order is proven past statements that cannot touch the
# ivars (a print, a local, an `if` with no ivar write); a conditional write
# keeps run-time ranks.

# One initialize; a statement between the writes that is no write (a puts)
# used to stop the proof. A method named before it reads @b first.
class A_33
  def b = @b
  def initialize
    @a = 1
    puts "init"
    @b = 2
  end
end
p A_33.new.instance_variables

# One initialize; a local assignment before the last write.
class A_34
  def c = @c
  def initialize
    @a = 1
    x_34 = 5
    @c = x_34
  end
end
p A_34.new.instance_variables

# One initialize; an if statement that assigns no ivar, before the last write.
class A_35
  def b = @b
  def initialize(n)
    @a = n
    if n > 0
      n += 1
    end
    @b = n
  end
end
p A_35.new(1).instance_variables, A_35.new(-1).instance_variables

# A conditional assignment in a class that would be a value type (scalar
# ivars, written only in initialize, no parent or subclass): it takes the
# pointer layout so that its ivars keep their ranks.
class Q_43
  def initialize(first)
    @a = 1
    @b = 2 if first
    @c = 3
    @b = 4 unless first
  end
end
p Q_43.new(true).instance_variables, Q_43.new(false).instance_variables
puts Q_43.new(false).inspect.gsub(/0x\h+/, "0x")

# Two versions assign different sets: {a,b} and {b,c}.
class A_16
  def initialize = (@a = 1; @b = 2)
end
x_16 = A_16.new
A_16.class_eval { def initialize = (@c = 3; @b = 2) } if ARGV.empty?
y_16 = A_16.new
p x_16.instance_variables, y_16.instance_variables
puts x_16.inspect.gsub(/0x\h+/, "0x"), y_16.inspect.gsub(/0x\h+/, "0x")

# Leanness control: one initialize assigning every ivar unconditionally,
# a helper naming @b first. Proven order, so no ranks are kept.
class A_42
  def b = @b
  def initialize
    @a = 1
    @b = 2
    @c = "c"
  end
end
p A_42.new.instance_variables
puts A_42.new.inspect.gsub(/0x\h+/, "0x")
p Marshal.dump(A_42.new)
