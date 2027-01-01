# A splat of run-time length beside a block, on a receiver that may be a program's object with a method of the name.
def try
  yield
rescue ArgumentError, TypeError => e
  e.class
end
none = ARGV.dup
one = ARGV.empty? ? [2] : []

class Own
  def sum(*a) = [:sum, a, block_given? ? yield(1) : nil]
  def any?(*a) = [:any, a, block_given? ? yield(1) : nil]
  def sort(*a) = [:sort, a, block_given? ? yield(1, 2) : nil]
  def minmax(a = 0) = [:minmax, a]
end
[Own.new, [3, 1, 2]].each do |o|
  [none, one].each do |a|
    p try { o.sum(*a) { |x| x * 2 } }
    p try { o.any?(*a) { |x| x == 3 } }
    p try { o.sort(*a) { |x, y| y <=> x } }
    p try { o.minmax(*a) }
  end
end

# a `&b` is made a block before the count is looked at, and the error is Kernel's
class Conv
  def to_proc
    puts "converted"
    proc { |x, y| y <=> x }
  end
end
class Raiser
  def raise(*) = puts("not called")
  def go(*a) = [3, 1].sort(*a) { |x, y| x <=> y }
end
b = Conv.new
p try { [3, 1].sort(*none, &b) }
p try { [3, 1].sort(*one, &b) }
p try { [3, 1].minmax(*one, &nil) }
p try { [3, 1].sort(*one, &5) }
p try { Raiser.new.go(1) }
nb = ARGV.empty? ? nil : b
p try { [3, 1].sort(*none, &nb) }
p try { [3, 1].sort(*one, &nb) }
