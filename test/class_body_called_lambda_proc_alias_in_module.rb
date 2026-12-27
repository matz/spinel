# A class P in a module, where P = ::Proc, reopens Proc: its own [] runs, and
# the literal's word does not.
module M
  P = ::Proc
  class P
    def [](*) = :own
  end
end
class A
  -> { private }[]
  def f = 1
end
p A.public_method_defined?(:f)
