# A define_singleton_method that replaces the module method it stands in, in
# a module classes extend (from an `included` hook too): each class answers
# the method's own body until that class, or a superclass, has run it, and
# the block's method over the environment of that run from then on. A
# subclass that has not run it inherits the superclass's; a module extending
# it keeps its own.
module Conf
  def self.included(mod)
    mod.extend(ClassMethods)
  end
  module ClassMethods
    def proxy_map
      map = {}
      self.define_singleton_method(:proxy_map) { map }
      map
    end
    def proxy(name)
      map = proxy_map
      map[name] ||= [name]
      map[name]
    end
  end
end
class Base
  include Conf
  proxy("Base") << "a"
end
class Out < Base
  proxy("Out") << "b"
end
class In < Base; end
p Base.proxy_map, Out.proxy_map, In.proxy_map
In.proxy("In") << "c"
p In.proxy_map.keys

module CM
  def table
    t = { owner: name }
    define_singleton_method(:table) { t }
    t
  end
  def counter
    n = 0
    define_singleton_method(:counter) { n += 1 }
    n
  end
end
class A; extend CM; end
class B < A; end
class C < A; end
class D; extend CM; end
module M2; extend CM; end
p C.table
p A.table, B.table
p C.table, D.table, M2.table
A.table[:x] = 1
p B.table, C.table
p A.counter, A.counter, B.counter, B.counter, A.counter
GC.start
p D.counter, D.counter, M2.counter, C.counter, B.counter
k = [A, B, C, D][ARGV.size + 1]
p k.table, k.counter
