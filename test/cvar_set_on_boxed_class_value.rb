# class_variable_set / _get / _defined? with the name written out on a
# boxed receiver that may be a class: the class's own variable, declared
# by the set, as on the class's constant; an Integer raises NoMethodError.
class A; end
class X < A; end
d = rand < 2 ? X : 5
p d.class_variable_defined?(:@@v)
p((d.class_variable_get(:@@v) rescue $!.class))
p d.class_variable_set(:@@v, 7)
p d.class_variable_get(:@@v)
p d.class_variable_defined?(:@@v)
p X.class_variable_get(:@@v)
p A.class_variable_defined?(:@@v)
e = rand < 2 ? 5 : X
p((e.class_variable_set(:@@w, 1) rescue $!.class))
