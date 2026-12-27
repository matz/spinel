# A Proc reopening that names other methods leaves a called visibility literal as a word of the class body
class Proc
  attr_reader :unrelated
  alias_method :run_it, :call
  private :curry
  attr_writer :call
  public :call, :[]
  include Comparable
  def method_missing(*) = 1
end
P = Proc
class A
  -> { private }.call
  def a = 1
end
class B
  lambda { private }[]
  def b = 1
  -> { public }.yield
  def c = 1
end
p [A.private_method_defined?(:a), B.private_method_defined?(:b), B.private_method_defined?(:c)]
# the body's last statement keeps its value
p(class C; -> { private; 5 }[]; end)
p(class D; -> { private; 7 }.yield; end)
