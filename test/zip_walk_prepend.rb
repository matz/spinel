# a module prepended to Range is no Array's
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
def g(a, b) = a.zip(b).map { |x, y| x * 2 }
def h(a, b) = a.zip(b).any? { |x, y| x == y }
def f(a, b) = a.zip(b).filter_map { |x, y| x * 2 }
def all = [g([1, 2, 3], [4, 5]), h([1, 2], [4, 5]), f([1, 2, 3], [4, 5])]
t { all }
module Mx
  def map(*a) = [71]
  def any?(*a) = 72
  def each(*a) = 73
end
Range.prepend(Mx)
t { all }
