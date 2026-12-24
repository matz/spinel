# `x.map(&:+)` where x is first seen as an object whose map yields two
# values, and later widens to that object or an Array: the Array's map
# hands one value, which `&:+` calls + on with no argument (the default).
class V
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def +(other = V.new(100)) = V.new(n + other.n)
end
class Two
  def map = [yield(V.new(1), V.new(2))]
end
xs = [Two.new, [V.new(5), V.new(6)]]
xs.each do |x|
  break "x" if ARGV.size > 99
  x = Two.new unless ARGV.size < 100
  p x.map(&:+).map(&:n)
end
