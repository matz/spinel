class Box
  def initialize
    @a = 1
    @b = 2
    @c = 3
  end

  def set_b(v)
    @b = v
  end

  def set_rev
    @c = 30
    @a = 10
  end
end

o = Box.new
o.remove_instance_variable(:@b)
o.instance_variable_set(:@b, 9)
p o.instance_variables
p o.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

o.remove_instance_variable(:@a)
o.set_b(99)
o.instance_variable_set(:@a, 7)
p o.instance_variables
p o.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

d = o.dup
p d.instance_variables
p d.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

o2 = Box.allocate
o2.set_rev
p o2.instance_variables
p o2.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

o3 = Box.new
o3.remove_instance_variable(:@b)
o3.set_b(42)
p o3.instance_variables
p o3.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

o4 = Marshal.load(Marshal.dump(o))
p o4.instance_variables
p o4.inspect.sub(/0x[0-9a-f]+/, "0xADDR")

class SubAry < Array
end
sa = SubAry.new
sa.instance_variable_set(:@a, 1)
sa.instance_variable_set(:@b, 2)
sa.instance_variable_set(:@c, 3)
sa.remove_instance_variable(:@b)
sa.instance_variable_set(:@b, 9)
p sa.instance_variables
p sa.dup.instance_variables
