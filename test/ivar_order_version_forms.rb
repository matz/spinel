# spinel: int64
# The listings of objects of two initialize versions, by every way an order
# is observed (inspect, Marshal, dup, ivar_get, nil, boxed, String, past 2^31).

# p and inspect of objects made by two versions, also inside an Array.
class A_22
  def initialize = (@a = 1; @b = 2)
end
x_22 = A_22.new
class A_22
  def initialize = (@b = 3; @a = 4)
end
y_22 = A_22.new
puts x_22.inspect.gsub(/0x\h+/, "0x"), y_22.inspect.gsub(/0x\h+/, "0x")
puts [x_22, y_22].inspect.gsub(/0x\h+/, "0x")

# Marshal.dump of objects made by two versions, and the order after load.
class A_23
  def initialize = (@a = 1; @b = 2)
end
x_23 = A_23.new
class A_23
  def initialize = (@b = 3; @a = 4)
end
y_23 = A_23.new
p Marshal.dump(x_23), Marshal.dump(y_23)
p Marshal.load(Marshal.dump(y_23)).instance_variables

# dup and clone keep each object's own order.
class A_28
  def initialize = (@a = 1; @b = 2)
end
x_28 = A_28.new
class A_28
  def initialize = (@b = 3; @a = 4)
end
y_28 = A_28.new
p x_28.dup.instance_variables, y_28.dup.instance_variables, y_28.clone.instance_variables

# instance_variables mapped through instance_variable_get, two versions.
class A_29
  def initialize = (@a = 1; @b = 2)
end
x_29 = A_29.new
A_29.class_eval { def initialize = (@b = 20; @a = 10) }
y_29 = A_29.new
p x_29.instance_variables.map { |v| x_29.instance_variable_get(v) }
p y_29.instance_variables.map { |v| y_29.instance_variable_get(v) }
p y_29.instance_variables.to_h { |v| [v, y_29.instance_variable_get(v)] }

# nil and nullable values in two versions.
class A_37
  def initialize(v)
    @a = nil
    @b = v
  end
end
x_37 = A_37.new(nil)
class A_37
  def initialize(v)
    @b = v
    @a = nil
  end
end
y_37 = A_37.new(ARGV.empty? ? 1 : nil)
p x_37.instance_variables, y_37.instance_variables
puts x_37.inspect.gsub(/0x\h+/, "0x"), y_37.inspect.gsub(/0x\h+/, "0x")

# Boxed (poly) ivar values, objects reached through a poly Array.
class A_38
  def initialize(v)
    @a = v
    @b = [v, "s"][0]
  end
end
x_38 = A_38.new(1)
class A_38
  def initialize(v)
    @b = v
    @a = "x_38"
  end
end
y_38 = A_38.new(:s)
[x_38, y_38, 3].each { |o_38| p o_38.instance_variables }
puts [x_38, y_38].inspect.gsub(/0x\h+/, "0x")

# String ivars (one mutable), two versions.
class A_39
  def initialize(s)
    @s = s
    @t = +"t"
  end
end
x_39 = A_39.new("a")
class A_39
  def initialize(s)
    @t = s + "!"
    @s = s
  end
end
y_39 = A_39.new("b")
y_39.instance_variable_get(:@t) << "?"
puts x_39.inspect.gsub(/0x\h+/, "0x"), y_39.inspect.gsub(/0x\h+/, "0x")
p Marshal.dump(y_39)

# Values past 2^31 in two versions.
class A_40
  def initialize = (@a = 3_000_000_000; @b = 2**40)
end
x_40 = A_40.new
class A_40
  def initialize = (@b = 2**40 + 1; @a = 4_000_000_000)
end
y_40 = A_40.new
p x_40.instance_variables, y_40.instance_variables
puts x_40.inspect.gsub(/0x\h+/, "0x"), y_40.inspect.gsub(/0x\h+/, "0x")

# instance_variable_set with literal names, in two versions.
class A_49
  def initialize
    instance_variable_set(:@a, 1)
    instance_variable_set(:@b, 2)
  end
  def ab = [@a, @b]
end
x_49 = A_49.new
class A_49
  def initialize
    instance_variable_set(:@b, 2)
    instance_variable_set(:@a, 1)
  end
end
y_49 = A_49.new
p x_49.instance_variables, y_49.instance_variables

# Versions taking keywords and a default; argument forms.
class A_62
  def initialize(a: 1, b: 2) = (@a = a; @b = b)
end
x_62 = A_62.new(b: 3)
class A_62
  def initialize(a = 1, *rest, b: 2, **kw)
    @b = b
    @a = a
  end
end
y_62 = A_62.new(5, b: 6)
z_62 = A_62.new(*[7], **{})
p x_62.instance_variables, y_62.instance_variables, z_62.instance_variables

# Versions that yield to new's block; the block reads the ivars so far.
class A_63
  def initialize = (@a = 1; yield(self); @b = 2)
end
A_63.new { |o_63| p o_63.instance_variables }
class A_63
  def initialize = (@b = 2; yield(self); @a = 1)
end
o_63 = A_63.new { |q_63| p q_63.instance_variables }
p o_63.instance_variables

# Two versions; the object frozen (heap representation) and listed.
class A_78
  def initialize = (@a = 1; @b = 2)
end
x_78 = A_78.new.freeze
class A_78
  def initialize = (@b = 2; @a = 1)
end
y_78 = A_78.new.freeze
p x_78.instance_variables, y_78.instance_variables, y_78.frozen?
