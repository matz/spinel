# A reader that leaves a block unused (take, drop, values_at), called with
# `&b` on a value that may be an Array or another class, answers the
# Array's own reading; a method_missing that forwards with __send__ too.
class D
  def initialize(o) = @o = o
  def get = @o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
end
class U
  def hi = 1
end
p D.new(U.new).hi
d = D.new([4, 5, 6])
d = "s" if ARGV.size > 99
p d.take(1)
o = [[4, 5, 6], "s"][ARGV.size]
b = ARGV.size > 5 ? nil : proc { |x| x * 10 }
p o.take(2, &b)
p o.drop(1, &b)
p o.values_at(0, 2, &b)
h = [{a: 1, b: 2}, "s"][ARGV.size]
p h.take(1, &b)
