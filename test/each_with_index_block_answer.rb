# each_with_index keeps no copy of its block's answer: a block ending in a
# String append or a raise has none that C can hold, and an Array pushed to at
# its end stays an Array of one class. The answer is still what the program's
# own each gets from its yield.
class Sel
  def initialize(keys, ops)
    @keys = keys
    @ops = ops
  end

  def describe
    out = +""
    @keys.each_with_index { |k, i| out << k << @ops[i] << ";" }
    out
  end
end
puts Sel.new(%w[a b], %w[= <]).describe

def each_late(xs)
  xs.each_with_index { |x, i| yield x if i > 0 }
end
s = +""
each_late(%w[a b c]) { |x| s << x }
puts s
%w[a b].each_with_index { |_, i| raise "past the end" if i > 1 }

class Source
  include Enumerable
  def each
    a = yield(3)
    b = yield(1)
    puts "fed #{a.inspect} #{b.inspect}"
    self
  end
end
Source.new.each_with_index { |x, i| x * 10 + i }

# next, redo and break in the block leave the index as it is
xs = [1.5, 2.5, 3.5]
ys = [2.0, 4.0, 8.0]
sum = 0.0
again = true
xs.each_with_index do |x, i|
  next if i == 0
  if again
    again = false
    redo
  end
  sum += x * ys[i]
end
p sum
p(xs.each_with_index { |x, i| break [x, i] if ys[i] > 3 })
p (1..4).each_with_index.map { |x, i| x * i }

# a counter of the program's own that steps first: a redo steps it again, and
# it may leave the array
def stepped(xs, ys, twice)
  i = -1
  sum = 0
  seen = []
  xs.each do |x|
    i += 1
    seen << ys[i]
    if twice && x == 2
      twice = false
      redo
    end
    sum += x * (ys[i] || 100)
  end
  [sum, i, seen]
end
p stepped([1, 2, 3], [4, 5, 6], false), stepped([1, 2, 3], [4, 5, 6], true)

def dotted(xs, ys)
  i = -1
  sum = 0
  xs.each { |x| i += 1; sum += x * ys[i] }
  sum
end
p dotted([1, 2, 3], [4, 5, 6])
begin
  p dotted([1, 2, 3], [4, 5])
rescue TypeError => e
  puts e.message
end
