# A boxed object of a class laid out by value (one Integer ivar) whose each yields: each with a block over it
# drives that each.
class P
  def initialize(n) = @n = n
  def each = yield(@n)
end
k = P
k = nil if ARGV.size > 99
k.new(4).each { |x| p x }
j = P
j = 1 if ARGV.size > 99
o = j.new(5)
o.each { |x| p x + 1 }
r = o.each { |x| x * 3 }
p r
