# A called lambda's visibility word stays as written when Proc gets its own
# [] or yield through a chain of constant aliases.
P = Proc
Q = P
class Q
  def [](*) = :own
  attr_reader :yield
end
class A
  lambda { private }[]
  -> { private }.yield
  def f = 1
end
p A.new.f
p A.public_method_defined?(:f)
