# In a program that reopens Array, String and Hash, a class over one of them
# that defines a builtin's method after a call of it: the earlier call runs
# the builtin's.
class String
  def shout = upcase + "!"
end
class Array
  def second = self[1]
end
class Hash
  def pairs = to_a
end

class S < String; end
s = S.new("ab")
p s.upcase, s.shout, s.respond_to?(:upcase), defined?(s.upcase)
s.each_char { |c| p c }
class S
  def upcase = :mine
  def each_char(&b) = :mine_too
end
p s.upcase, s.respond_to?(:upcase)
p s.each_char { |c| p c }

class A < Array; end
class A2 < A; end
a = A2.new([3, 1])
p a.first, a.second, a.sort, a.respond_to?(:first), defined?(a.first)
class A
  def first = :mine
end
class A2
  def sort = :mine_too
end
p a.first, a.second, a.sort

class H < Hash; end
h = H.new
h[:a] = 1
p h.size, h.pairs
class H
  def size = :mine
end
p h.size, h.pairs
