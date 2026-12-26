# A called lambda's value and word with a Proc that has its own call, and a
# program whose other class defines a proc method.
class Other
  def proc = 0
end
class A
  lambda { private }[]
  def f = 1
end
p A.public_method_defined?(:f)
class Proc
  def call = :own
end
class B
  V = -> { private; 5 }.call
  def g = 1
end
p B::V
p B.public_method_defined?(:g)
# A module's own Proc class is not Proc.
module M
  class Proc
    def call = :mine
  end
end
class C
  V = -> { private; 5 }.call
  def h = 1
end
p C::V
p C.public_method_defined?(:h)
