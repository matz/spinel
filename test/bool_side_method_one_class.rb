# A method only FalseClass (or only TrueClass) defines, itself or through a
# module it includes, called on true or false: the side whose class has no
# such method raises NoMethodError for the value, as CRuby does.
module Desc
  def default = "value #{inspect}"
end
class FalseClass
  include Desc
end
p false.default
class FalseClass
  def num = 1
  def sym = :s
end
class TrueClass
  def ary = [1]
end
p false.num
p false.sym
p true.ary
x = ARGV.empty?
begin
  p x.default
rescue NoMethodError => e
  p e.message
end
begin
  p x.num
rescue NoMethodError => e
  p e.message
end
y = !x
p y.default
begin
  p y.ary
rescue NoMethodError => e
  p e.message
end
p x.ary
