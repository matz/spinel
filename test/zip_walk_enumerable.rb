# a count or an any? the program gives Enumerable is no Array's
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
module Enumerable
  def count = 73
  def any? = 73
  def all? = 73
  def none? = 73
  def one? = 73
end
def g1(a, b) = a.zip(b).count { |x, y| x == y }
t { g1([1, 2], [1, 3]) }
def g2(a, b) = a.zip(b).any? { |x, y| x == y }
t { g2([1, 2], [1, 3]) }
def g3(a, b) = a.zip(b).all? { |x, y| x == y }
t { g3([1, 2], [1, 3]) }
def g4(a, b) = a.zip(b).none? { |x, y| x == y }
t { g4([1, 2], [1, 3]) }
def g5(a, b) = a.zip(b).one? { |x, y| x == y }
t { g5([1, 2], [1, 3]) }
# ...and a filter_map it gives is, for an Array has none of its own
module Enumerable
  def filter_map
    r = []
    each { |v| w = yield(v); r << w if w }
    r << 99
  end
end
def g6(a, b) = a.zip(b).filter_map { |x, y| x * 2 }
t { g6([1, 2], [4, 5]) }
