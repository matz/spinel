# A computed instance_variable_set puts its name among the declared ivars in the order of the sets
class Box
  def initialize = (@a = 0)
end
o = Box.new
n = ["@p", "@q"].first
o.instance_variable_set(n, 1)
o.instance_variable_set("@b", 2)
p o.instance_variables
puts o.inspect.sub(/0x\h+/, "0xX")
o.instance_variable_set(:@c, 3)
p o.instance_variables

class Late
  def initialize = (@a = 0)
  def setb = (@b = 5)
  def setc = (@c = 6)
end
l = Late.new
l.instance_variable_set(["@x"].first, 1)
l.setb
l.instance_variable_set(["@y"].first, 2)
l.setc
p l.instance_variables
puts l.inspect.sub(/0x\h+/, "0xX")
l2 = Late.new
l2.setb
l2.instance_variable_set(["@x"].first, 1)
l2.setc
p l2.instance_variables
puts l2.inspect.sub(/0x\h+/, "0xX")
l3 = Late.new
l3.setc
l3.setb
l3.instance_variable_set(["@x"].first, 1)
p l3.instance_variables

class Plain
end
q = Plain.new
q.instance_variable_set(["@m", "@n"].last, 1)
q.instance_variable_set(:@z, 2)
q.instance_variable_set(["@m", "@n"].first, 3)
p q.instance_variables
puts q.inspect.sub(/0x\h+/, "0xX")

d = l2.dup
p d.instance_variables
l2.remove_instance_variable(:@x)
p l2.instance_variables
l2.instance_variable_set(["@x"].first, 9)
p l2.instance_variables
p l2.instance_variable_get(:@x), l2.instance_variable_defined?(:@x)

things = [Box.new, Late.new, Plain.new]
things.each_with_index do |t, i|
  t.instance_variable_set(["@k#{i}"].first, i)
  t.instance_variable_set("@lit", i)
  p t.instance_variables
end
