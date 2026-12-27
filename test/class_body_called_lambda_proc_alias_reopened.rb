# A constant set to a value that reads Proc reopens it: its own [] runs, not the literal
X = Proc.itself
class X; def [](*) = :own; end
class A
  lambda { private }[]
  def a = 1
end
p A.private_method_defined?(:a)
class Proc
  attr_reader :yield
end
class B
  -> { private }.yield
  def b = 1
end
p B.private_method_defined?(:b)
