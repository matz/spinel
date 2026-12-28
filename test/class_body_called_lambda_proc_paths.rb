# A program's own Proc classes in a namespace are not Proc: their call
# leaves a called lambda's value and word as they are.
module M; end
class M::Proc
  def call = :mine
end
class B
  V = -> { private; 5 }.call
  def g = 1
end
p B::V
p B.public_method_defined?(:g)
class Q; end
class Q
  class Proc
    def [](*) = :own
  end
end
class W
  lambda { private }[]
  def f = 1
end
p W.public_method_defined?(:f)
