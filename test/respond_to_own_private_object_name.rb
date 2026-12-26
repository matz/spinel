# respond_to? and method_defined? on a class's own def of a name every object
# has (to_s, inspect, hash), made private or protected: the class's own
# visibility answers, not Object's public method. Also an Enumerable or
# Comparable method the includer makes private or protected.

class E1; def to_s = "e"; private :to_s; end
class E2; private; def inspect = "i"; end
class E3; def hash = 1; protected :hash; end
class E4; def to_s = "p"; end
class E5 < E1; end
class E6 < E1; def to_s = "6"; end

class E7; def to_s = "7"; end
p E7.new.respond_to?(:to_s)
class E7; private :to_s; end
p E7.new.respond_to?(:to_s)

p [E1.new.respond_to?(:to_s), E1.new.respond_to?(:to_s, true)]
p [E2.new.respond_to?(:inspect), E2.new.respond_to?(:inspect, true)]
p [E3.new.respond_to?(:hash), E3.new.respond_to?(:hash, true)]
p E4.new.respond_to?(:to_s)
p [E5.new.respond_to?(:to_s), E6.new.respond_to?(:to_s)]
p E1.new.respond_to?(:inspect)

# a value that holds one of several classes
def chk(o) = o.respond_to?(:to_s)
p [chk(E5.new), chk(E6.new), chk(E1.new)]
x = ARGV.empty? ? E1.new : E6.new
p x.respond_to?(:to_s)
y = ARGV.empty? ? E6.new : E1.new
p y.respond_to?(:to_s)
def chk2(o) = [o.respond_to?(:to_s, true), o.respond_to?(:inspect)]
p [chk2(E1.new), chk2(E6.new), chk2(1), chk2("s"), chk2(nil)]
z = [E1.new, 2, "x", E4.new, E3.new]
p z.map { |v| v.respond_to?(:to_s) }
p z.map { |v| v.respond_to?(:hash) }
p z.map { |v| v.respond_to?(:hash, true) }
fl = ARGV.size == 0
p z.map { |v| v.respond_to?(:to_s, fl) }

# self's answer inside the class
class E8
  def to_s = "8"
  private :to_s
  def me = respond_to?(:to_s)
  def me2 = respond_to?(:to_s, true)
  def me3 = respond_to?(:inspect)
end
p [E8.new.me, E8.new.me2, E8.new.me3]
p [E1.method_defined?(:to_s), E1.private_method_defined?(:to_s), E3.protected_method_defined?(:hash)]

# a module's def, made private by the includer
module Pub; def frozen? = false; end
class E9; include Pub; private :frozen?; end
class E10; include Pub; end
p [E9.new.respond_to?(:frozen?), E10.new.respond_to?(:frozen?)]
module Pub2; def to_s = "x"; end
class E11; include Pub2; private :to_s; end
p E11.new.respond_to?(:to_s)

# Enumerable and Comparable names the includer makes private or protected
class F1; include Enumerable; def each; yield 1; end; private :map; end
class F2 < F1; public :map; end
class F3; include Enumerable; private :map; public :map; end
class F4; include Comparable; protected :between?; end
class F5; include Enumerable; private :map; end
class F6; include Enumerable; protected :first; end
class F7; include Comparable; private :clamp; end
p [F1.new.respond_to?(:map), F2.new.respond_to?(:map), F3.new.respond_to?(:map), F4.new.respond_to?(:between?)]
p [F1.method_defined?(:map), F2.method_defined?(:map), F3.method_defined?(:map), F4.method_defined?(:between?)]
p [F1.private_method_defined?(:map), F4.protected_method_defined?(:between?), F1.new.respond_to?(:map, true)]
p [F1.new.respond_to?(:select), F1.method_defined?(:select)]
p [F5.new.respond_to?(:map), F5.method_defined?(:map), F6.new.respond_to?(:first), F6.method_defined?(:first)]
p F7.new.respond_to?(:clamp)

# the word in force where the call runs, before a later reopening's word
class B1; include Enumerable; def each = yield(1); private :map; end
p [B1.new.respond_to?(:map), B1.method_defined?(:map)]
class B1; public :map; end
p [B1.new.respond_to?(:map), B1.method_defined?(:map)]
