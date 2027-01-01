# A class macro that only loops over its names and calls another macro for each, which keeps locals of its own.
module Memo
  def memoize_one(name, by = 0)
    orig = instance_method(name)
    cache = {}
    define_method(name) { |*a| cache[a] ||= orig.bind(self).call(*a) + by }
  end

  def memoize(*names)
    names.each { |n| memoize_one(n) }
  end

  def memoize_by(*names)
    names.each_with_index { |n, i| memoize_one(n, i + 1) }
  end
end

class Calc
  extend Memo
  def twice(x) = (puts "twice #{x}"; x * 2)
  def thrice(x) = (puts "thrice #{x}"; x * 3)
  def square(x) = x * x
  def cube(x) = x * x * x
  memoize :twice, :thrice
  memoize_by :square, :cube
end

c = Calc.new
p c.twice(2), c.twice(2), c.thrice(2), c.twice(3), c.thrice(2)
p c.square(3), c.cube(2)
p Calc.instance_methods(false).sort
