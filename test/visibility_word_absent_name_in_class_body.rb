# A visibility word that stands as a statement of a class's body raises
# NameError at the first name no method of the class has, as CRuby's does,
# and the names ahead of it have changed.
def t
  yield
rescue NameError => e
  "#{e.class}: #{e.message}"
end

class Base
  def a = 1
  def b = 2
end

p t { class Solo; private :nope_solo; end; :none }
p t { class Base; public :a, :nope_base; end; :none }
p t { class Base; private :b, :nope_tail; end; :none }
p t { Base.new.b }
p t { Base.new.a }
module Mixed
  def q = 1
end
p t { module Mixed; private :nope_mod; end; :none }
p t { class Base; protected :nope_prot; end; :none }
p t { class Base; private_class_method :nope_cm; end; :none }
p t { class Base; public "a", "nope_str"; end; :none }
p t { class Base; private [:a, :nope_arr]; end; :none }
p t { Base.new.a }

# names the class does have: its own, a superclass's, a mixin's, an
# attribute's, Object's and Kernel's, a builtin superclass's
class Sub < Base
  include Mixed
  include Comparable
  attr_accessor :v
  private :a, :q, :v=, :puts, :dup, :initialize, :between?
  public :to_s, :b, :v, :send
end
class Err < StandardError
  private :message
end
class List < Array
  private :push
end
class Array
  private :rotate
end
Pair = Struct.new(:l, :r) do
  private :r
end
p t { Sub.new.a }
p t { Sub.new.q }
p Sub.new.b, Sub.new.v, t { Pair.new(1, 2).r }, Pair.new(1, 2).l
