# `method(name)` by a run-time name captures in one arm per name it may
# take. An arm for a name the class lacks tests respond_to_missing? where
# it captures, so the test is written out even where the Method is only
# asked its name or arity: the build called an undeclared function.
class A
  def method_missing(n, *a) = n == :q ? "mm" : super
  def respond_to_missing?(n, p = false) = n == :q || super
  def zz(a, b = 1) = a
end

def att = 1

names = [:q, :att, :zz]
k = names[2]
p A.new.method(k).name
p A.new.method(k).arity
p att
