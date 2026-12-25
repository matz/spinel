# A method defined with def and again with define_method, before a later
# opening prepends a module that has the name: each call runs the version
# that is live where it runs.
class First
  def e(a) = [1, a]
  def self.f = new.e(5)
end
p First.f, First.new.e(0)
class First; define_method(:e) { |a| [2, a, @z] }; end
p First.f, First.new.e(0)
module Over; def e(a) = [:over, super]; end
class First; prepend Over; end
p First.f, First.new.e(0)

class Second
  define_method(:e) { 1 }
  def self.f = new.e
end
p Second.f
class Second; def e = 2; end
p Second.f
class Second; define_method(:e) { 3 }; end
p Second.f
module Plain; def e = :plain; end
class Second; prepend Plain; end
p Second.f

class Side
  def self.s = :s1
  def self.t = s
end
p Side.t
class Side; define_singleton_method(:s) { :s2 }; end
p Side.t
module Aside; def s = [:aside, super]; end
Side.singleton_class.prepend Aside
p Side.t

Pair = Struct.new(:v) do
  def e = v
  def self.f = new(3).e
end
class Under < Pair; def e = [v, :q]; end
p Pair.f, Under.f
class Under; define_method(:e) { v * 3 }; end
p Pair.f, Under.f
module Last; def e = [:last, super]; end
class Under; prepend Last; end
p Pair.f, Under.f
