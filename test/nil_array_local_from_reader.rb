# A local that holds a reader's answer is nil where the class's initialize
# left the Array instance variable unset. A call on the local raises
# NoMethodError, as a call on the instance variable or on the reader does.
class K
  def initialize(set)
    @a = ["x", "y"] if set
    @n = [1, 2] if set
  end

  def a = @a
  attr_reader :n

  def size_of
    xs = @n
    xs.size
  end

  def firsts
    a = @a
    return "none" unless a
    a.first + a.last
  end
end

def first_of(x) = x.first
def sum_of(n) = n.sum

def try
  yield
rescue NoMethodError => e
  e.message
end

k = K.new(false)
t = K.new(true)
x = k.a
n = k.n

puts try { x << "q" }
puts try { x.push("q") }
puts try { x[0] }
puts try { x.first }
puts try { x.first(2) }
puts try { x.last }
puts try { x.map { |v| v } }
puts try { x.select { |v| v } }
puts try { x.join }
puts try { x.reverse }
puts try { x.index("x") }
puts try { x.clear }
puts try { x.size }
puts try { x.each { |v| p v } }
puts try { n.sum }
puts try { n << 3 }
puts try { k.size_of }
puts try { first_of(k.a) }
puts try { sum_of(k.n) }
p x.nil?, x.to_a, x.inspect, x&.first, (x ? x.first : 0)
p k.firsts

y = t.a
m = t.n
y << "z"
m << 3
p y, y.first, y.last, y[0], y.join, y.reverse, y.index("y"), y.size
p m, m.sum, t.size_of, t.firsts, first_of(t.a), sum_of(t.n)

# A splat's to_a and a block argument's call run ahead of the raise.
class Conv
  def to_a
    puts "to_a"
    ["p", "q"]
  end
end

def make_block
  puts "make_block"
  proc { |v| v == "z" }
end

conv = [Conv.new, 3][0]
puts try { x.push(*conv) }
puts try { x.first(&make_block) }
puts try { x.any?(&make_block) }
p y.push(*conv), y.any?(&make_block)
