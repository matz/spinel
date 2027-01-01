# A class of the program has a method of a builtin's name that takes a rest: a call of the builtin with a splat whose
# length only the run time knows still takes the count the splat holds.
class Own
  def first(*a) = [:first, a]
  def min(*a) = [:min, a]
  def max(*a) = [:max, a]
  def any?(*a) = [:any, a]
  def sum(*a) = [:sum, a]
  def rotate(*a) = [:rotate, a]
  def flatten(*a) = [:flatten, a]
  def to_a(*a) = [:to_a, a]
  def round(*a) = [:round, a]
  def pow(*a) = [:pow, a]
  def center(*a) = [:center, a]
  def upcase(*a) = [:upcase, a]
end
def try
  yield
rescue ArgumentError, TypeError => e
  e.class
end
none = ARGV.dup
one = ARGV.empty? ? [2] : []
three = ARGV.empty? ? [1, 2, 3] : []

ary = [3, 1, 2]
enum = ary.each
[none, one, three].each do |a|
  p try { ary.first(*a) }
  p try { enum.first(*a) }
  p try { (1..3).first(*a) }
  p try { ary.min(*a) }
  p try { (1..3).max(*a) }
  p try { { 5 => 6 }.max(*a) }
  p try { ary.any?(*a) }
  p try { enum.any?(*a) }
  p try { ary.sum(*a) }
  p try { enum.sum(*a) }
  p try { ary.rotate(*a) }
  p try { [[1, [2]], 3].flatten(*a) }
  p try { ary.to_a(*a) }
  p try { 17.round(*a) }
  p try { 2.547.round(*a) }
  p try { 17.pow(*a) }
  p try { "ab".upcase(*a) }
end
p "ab".center(*(one.map { 6 }))
p ary.max(*one) { |a, b| b <=> a }

# the program's method takes the whole list, also from a variable of either class
[Own.new, ary].each do |o|
  p o.first(*none)
  p o.first(*one)
  p o.max(*none)
  p o.rotate(*one)
end
p Own.new.any?(*three)
p Own.new.round(*one)
