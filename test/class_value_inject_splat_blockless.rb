# `inject(*a)` with no block on a value that may be a class with its own `inject`:
# the class takes any count its method does, the builtin raises past two.
class K
  def self.inject(*a) = [a, block_given?]
  def self.reduce(a = 0, b = 1, c = 2) = [a, b, c]
end
def f(t, a) = t.inject(*a)
def g(t, a) = t.reduce(9, *a)
def h(t, a) = t.reduce(*a)
def e
  yield
rescue ArgumentError, LocalJumpError => x
  puts "#{x.class}: #{x.message}"
end
p f(K, []), f(K, [5]), f(K, [5, 6]), f(K, [1, 2, 3, 4])
p f([1, 2], [5, :+]), f([1, 2], [:+]), f(1..4, [:*])
p g(K, []), g(K, [1]), g(K, [1, 2]), g([1, 2], [:+])
p h(K, []), h(K, [1, 2, 3]), h([3, 4], [:+])
e { f([1, 2], [1, 2, 3]) }
e { h(K, [1, 2, 3, 4]) }
