# A class passed to a method of the program's named like a comparison
# (`def include?(o)`) may be kept and built there: its Class
# value escapes, so a `new` on the parameter has an arm for it.
class Maker
  def include?(o) = (@got = o.new("x"); true)
  def got = @got
end
class Base
  def initialize(n) = @n = n
  def n = @n
end
class Forest < Base; end
p Forest.new(3).n
p Maker.new.tap { |m| m.include?(Forest) }.got.n
