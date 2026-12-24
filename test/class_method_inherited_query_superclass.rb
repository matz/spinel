# A class method that a class below inherits, which asks method_defined? of a
# name known at run time beside a call that reads the class it runs on.
module Mx
  def pair(n) = [method_defined?(n), superclass]
  def above(n) = [method_defined?(n), superclass.method_defined?(n)]
  def above_first(n) = [superclass.method_defined?(n), method_defined?(n)]
  def public_above(n) = [method_defined?(n), superclass.public_method_defined?(n)]
  def own(n) = method_defined?(n) && !superclass.method_defined?(n)
  def words(n) = [method_defined?(n), superclass.name, to_s, name]
  def first_of(n) = [method_defined?(n), ancestors.first, self == B]
end

class Module
  def macro_pair(n) = [method_defined?(n), superclass]
end

class A
  extend Mx
  def base = 0
end
class B < A
  def extra = 1
end

[A, B].each { |k| p k }
p A.pair(:base), B.pair(:base)
p A.above(:base), B.above(:base), B.above(:extra)
p A.above_first(:base), B.above_first(:base), B.above_first(:extra)
p A.public_above(:base), B.public_above(:base)
p A.own(:base), B.own(:base), B.own(:extra)
p A.words(:base), B.words(:base)
p A.first_of(:base), B.first_of(:extra)
p A.macro_pair(:base), B.macro_pair(:base)
