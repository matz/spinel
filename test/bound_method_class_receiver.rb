# Binding a class value to a boxed-self method stored the box's payload word
# as the Method's self, but a class kept by id carries its id in v.i, not a
# pointer -- the collector's scan and the call's unboxing each read that id
# as a name pointer and crashed. The bind keeps the SP_BM_SELF_CLASS form:
# a name only where the class is named (SP_CLASS_BY_NAME), its id in
# self_cls otherwise.
class Object
  def itself2 = self
end

# a builtin class is an id-boxed class value
v = [String, 3][ARGV.length]
p Object.instance_method(:itself2).bind(v).call

# a user-defined class is a name-boxed class value
class Foo; end
w = [Foo, 3][ARGV.length]
p Object.instance_method(:itself2).bind(w).call

# two binds of one class are equal; of two classes are not
u = Object.instance_method(:itself2)
m = u.bind(v)
same_class = u.bind([String, 3][ARGV.length])
p m == same_class
p m.hash == same_class.hash
p m == u.bind([Integer, 3][ARGV.length])

# These receivers also have a zero self word, but only one is a class.
on_nil = u.bind([nil, 3][ARGV.length])
on_zero = u.bind([0, "x"][ARGV.length])
p m == on_nil
p on_nil == m
p m.eql?(on_nil)
p on_nil.eql?(m)
p m == on_zero
p on_zero == m
p m.eql?(on_zero)
p on_zero.eql?(m)
