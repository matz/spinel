# spinel: not-cruby -- `super_method` of a Method local that may hold more
# than one method has no one parent to bind, and raises NotImplementedError
# where CRuby answers.
class Parent
  def f(x) = [:parent_f, x]
end
class Child < Parent
  def f(x) = [:child_f, x]
end
def parent_of(m, flag)
  m = Child.new.method(:f) if flag
  m.super_method
end
begin
  p parent_of(Child.new.method(:f), false).call(1)
rescue NotImplementedError
  puts "super_method: NotImplementedError"
end
# The same through a copy of the local: `m.dup` holds what `m` holds.
def parent_of_copy(m, flag)
  m = Child.new.method(:f) if flag
  [m.dup.super_method, m.clone.super_method]
end
begin
  p parent_of_copy(Child.new.method(:f), false).length
rescue NotImplementedError
  puts "dup.super_method: NotImplementedError"
end
