# A sort_by or min_by key that calls a method its builtin element lacks raises
# NoMethodError for that method, though a user class defines the name: only
# a reopening of the element's class answers it.
class P0
  def nope(x) = nil
end
begin
  [3, 1].sort_by { |a| a.nope.tap { } }
rescue NoMethodError => e
  p e.name
end
begin
  [3, 1].sort_by { |a| a.nope }
rescue NoMethodError => e
  p e.name
end
begin
  p ["b", "a"].min_by { |a| a.nope }
rescue NoMethodError => e
  p e.name
end
class Integer
  def neg_key = -self
end
p [1, 3, 2].sort_by { |a| a.neg_key }
class Object
  def obj_key = 0
end
p [3, 1].sort_by { |a| a.obj_key }
module Kernel
  def kern_key = 1
end
p [3, 1].sort_by { |a| a.kern_key }
