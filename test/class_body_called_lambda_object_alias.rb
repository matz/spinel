# A Proc class opened through an alias of Object is Proc, so its own []
# runs and the literal's word does not.
O = Object
class O
  class Proc
    def [](*) = :own
  end
end
class A
  lambda { private }[]
  def f = 1
end
p A.public_method_defined?(:f)
