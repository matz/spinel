# Definitions told to a class from outside its body: K.define_method, K.attr_accessor, K.alias_method, their sends, and
# a class_eval whose block only defines.
class Other
  def q = :q
end
Other.define_method(:a) { :a }
Other.send(:define_method, :b) { |x| [x, self.class] }
x = 5
Other.define_method(:c) { x += 1 }
Other.attr_accessor :d
Other.alias_method :z, :q
Other.send(:alias_method, :y, :a)
Other.send(:attr_reader, :e)
o = Other.new
o.d = 4
p o.a, o.b(1), o.c, o.c, x, o.d, o.z, o.y, o.e

class Bare; end
Bare.class_eval { define_method(:a) { :a }; define_method("b") { x } }
Bare.module_eval { define_method(:c) { [a, b] } }
p Bare.new.c, Bare.instance_methods(false).sort

# in a class body, on a module the class includes
class K
  module Gen; end
  include Gen
  n = 3
  Gen.define_method(:a) { n }
  Gen.module_eval { define_method(:b) { :b } }
  def a = [super, :over]
end
p K.new.a, K.new.b, K.instance_methods(false), K::Gen.instance_methods(false).sort

# a block that holds defs beside accessors, in a class or module body
class W
  class In; end
  In.class_eval do
    def a = 1
    define_method(:b) { 2 }
    attr_accessor :c
    def d = c
  end
end
i = W::In.new
i.c = 7
p i.a, i.b, i.d
module N
  Bare.class_eval do
    attr_reader :t
    def u = [t, a]
  end
end
p Bare.new.u
