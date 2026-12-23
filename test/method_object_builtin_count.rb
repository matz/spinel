# a Method object of a program's method on a builtin class checks the argument count
class Integer
  def none = :none
  def two(a, b) = [a, b]
end
class String
  def pair(a, b) = [a, b]
end
class Array
  def one(a) = [self, a]
  def zero = 0
end
def t
  p yield
rescue ArgumentError => e
  puts e.message
end
m = 6.method(:none)
t { m.call }
t { m.call(1) }
t { m.(1, 2) }
t { m[1] }
t { 6.method(:two).call(1) }
t { 6.method(:two).call(1, 2) }
t { 6.method(:two).call(1, 2, 3) }
t { 6.method(:two).call }
t { 6.method(:two).call(1) { } }
t { "s".method(:pair).call(1) }
t { [1].method(:one).call }
t { [1].method(:one).call(2) }
t { [1].method(:zero).call(2) }

# bind_call counts its arguments without the receiver
class String; def bc(a) = a; def bz = 0; end
class Integer; def bc(a) = a; end
class Float; def bc(a) = a; end
class Range; def bc(a) = a; end
class Array; def bc(a) = a; end
t { "s".method(:bc).unbind.bind_call("s") }
t { "s".method(:bc).unbind.bind_call("s", 1) }
t { "s".method(:bc).unbind.bind_call("s", 1, 2) }
t { "s".method(:bz).unbind.bind_call("s") }
t { "s".method(:bz).unbind.bind_call("s", 1) }
t { 7.method(:bc).unbind.bind_call(7) }
t { 7.method(:bc).unbind.bind_call(7, 1, 2) }
t { 7.method(:bc).unbind.bind(7).call }
t { 1.5.method(:bc).unbind.bind_call(1.5) }
t { 1.5.method(:bc).unbind.bind_call(1.5, 1, 2) }
t { (1..2).method(:bc).unbind.bind_call(1..2) }
t { [1].method(:bc).unbind.bind_call([1]) }
t { [1].method(:bc).unbind.bind_call([1], 2) }
