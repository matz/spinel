# count(v), any?(v) and their siblings with a block handed on beside the
# value, in a program that has a method_missing: the value form is the
# builtin's where the receiver is no object of the class that has it, and
# leaves the block unused.
class Wrap
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end
def cnt(t, v, &b) = t.count(v, &b)
def any(t, v, &b) = t.any?(v, &b)
def pick(n) = n == 0 ? [3, 1, 2, 2] : n == 1 ? "hello" : Wrap.new([2, 2, 5])
3.times do |i|
  x = pick(i)
  puts cnt(x, i == 1 ? "l" : 2).inspect
end
puts any(pick(0), 2).inspect
puts any(pick(0), 7).inspect
d = Wrap.new([3, 1, 2])
puts d.count(2).inspect
puts d.count.inspect
puts d.count { |v| v > 1 }.inspect
puts d.any?(3).inspect
puts d.any?(9).inspect
puts d.any? { |v| v > 2 }.inspect
puts Wrap.new("hello").count("l").inspect
puts Wrap.new(Wrap.new([1, 1, 4])).count(1).inspect
