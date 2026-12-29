# A visibility word in a mixin with no def of the name, then a later def in the class: respond_to? before the def
module Comparable; private :==; end
class A1; include Comparable; end
p A1.new.respond_to?(:==)
class A1; def ==(o) = true; end
p A1.new.respond_to?(:==)

class A2a; def to_s = "a"; end
module M2; private :to_s; end
class A2 < A2a; include M2; end
p A2.new.respond_to?(:to_s)
class A2; def to_s = "b"; end
p A2.new.respond_to?(:to_s)

# a subclass of a builtin class with its own def of an Object name
class S3 < String; def to_s = "s"; end
p S3.new("x").respond_to?(:to_s)
class S4 < String; private def to_s = "s"; end
p S4.new("x").respond_to?(:to_s), S4.new("x").respond_to?(:to_s, true)
class H5 < Hash; def inspect = "h"; end
p H5.new.respond_to?(:inspect)
