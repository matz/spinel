# A method added to `module Comparable` calls p bare, and Numeric, which a
# Rational reaches before Kernel, has p as an alias of a method of its own.
class Numeric
  def original(x) = "N#{x}"
  alias p original
end
module Comparable
  def qa = p(1)
end
puts Rational(1, 2).qa
