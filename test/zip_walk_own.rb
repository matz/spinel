# a zip walk beside methods the program gives the builtins
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
class Array
  def [](i) = 1000
  def size = 1
end
class Range
  def sum = 66
  def each = 1
end
module Enumerable
  def count = 55
end
A = [1, 2]
class Integer
  def -(o)
    A << 1 if A.length < 5
    self + o
  end
end
def z1 = [1, 2].zip([3, 4]).sum { |x, y| x * y }
t { z1 }
def z2 = [1, 2].zip([3, 4]).map { |x, y| x * y }
t { z2 }
def z3 = [1, 2].zip([3, 4]).count { |x, y| x < y }
t { z3 }
def z4 = [1, 2].zip([3, 4]).any? { |x, y| x * y > 3 }
t { z4 }
def z5 = A.zip([3, 4, 5]).sum { |x, y| x - y }
t { z5 }
p A.length
