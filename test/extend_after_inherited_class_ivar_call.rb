# A class-level ivar an inherited class method writes is the calling class's,
# also for a call ahead of an extend of a module defining the same name: the
# call runs the inherited method, the calls after the extend the module's.
class Base
  def self.token_prefix(value = nil); @token_prefix = value if value; @token_prefix || name.downcase; end
end
module Loud
  def token_prefix(value = nil); @token_prefix = value.upcase if value; @token_prefix || "loud"; end
end
class A < Base; token_prefix "pst"; extend Loud; end
class B < Base; extend Loud; token_prefix "pst"; end
class C < Base; token_prefix "pst"; end
p [A.instance_variable_get(:@token_prefix), Base.instance_variable_get(:@token_prefix), A.token_prefix]
p [B.instance_variable_get(:@token_prefix), B.token_prefix]
p [C.instance_variable_get(:@token_prefix), C.token_prefix]
A.token_prefix "abc"
p A.token_prefix

# the extend at the top level, and in a reopening
class D < Base; end
D.token_prefix "top"
D.extend Loud
p [D.instance_variable_get(:@token_prefix), Base.instance_variable_get(:@token_prefix), D.token_prefix]
class E < Base; token_prefix "one"; end
class E; extend Loud; end
p [E.instance_variable_get(:@token_prefix), Base.instance_variable_get(:@token_prefix)]
E.token_prefix "two"
p E.token_prefix

# an explicit self, and a call after the extend in the same body
class G < Base; self.token_prefix "gg"; p instance_variable_get(:@token_prefix); extend Loud; token_prefix "hh"; end
p [G.token_prefix, Base.token_prefix, Base.instance_variable_get(:@token_prefix)]
