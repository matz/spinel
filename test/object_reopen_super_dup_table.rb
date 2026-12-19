# The dup of a program object through a super in a reopened Object#dup, and the dup of a boxed one, has the
# instance variables a computed name set, which the copy hook reads.
class Object
  def dup = super
end

class K
  def initialize_copy(o)
    puts "hook sees #{instance_variable_get(:@extra).inspect}"
  end
end

class Plain; end

name = [:@extra][0]
k = K.new
k.instance_variable_set(name, 7)
d = k.dup
p d.instance_variable_get(name), k.instance_variable_get(name)
d.instance_variable_set(name, 8)
p d.instance_variable_get(name), k.instance_variable_get(name)

s = Plain.new
s.instance_variable_set(name, 3)
t = s.dup
p t.instance_variable_get(name), t.class

x = [k, 1].first
u = x.dup
p u.instance_variable_get(name), u.instance_variable_get(:@extra)
v = x.clone
p v.instance_variable_get(name)
