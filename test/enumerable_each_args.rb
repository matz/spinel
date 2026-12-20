# Enumerable's to_a/entries/to_h/each_entry/each_with_index/reverse_each
# hand their arguments, keywords included, to #each.
require "stringio"

class Counter
  include Enumerable
  def each(n = 2)
    n.times { |i| yield i }
    self
  end
end

c = Counter.new
p c.to_a
p c.to_a(3)
p c.entries(3)
p c.to_h(3) { |i| [i, i * 2] }
p c.each_entry(3).to_a
p c.each_entry(3) { |i| print i }.class
p c.each_with_index(3) { |i, j| print i, j }.class
p c.each_with_index(3).to_a
p c.reverse_each(3) { |i| print i }.class
p c.reverse_each(3).to_a
args = [4]
p c.to_a(*args)

# a yield of one value or of several: Enumerable packs the several
class Pairs
  include Enumerable
  def each(n = 2)
    n.times { |i| i.even? ? yield(i, i * 10) : yield(i) }
    self
  end
end
p Pairs.new.to_a(3)

class Stepper
  include Enumerable
  def each(limit: 2, step: 1)
    0.step(limit - 1, step) { |i| yield i }
  end
end
p Stepper.new.to_a(limit: 5, step: 2)
p Stepper.new.to_a

p StringIO.new("ab\ncd\n").to_h(1) { |ch| [ch, ch.ord] }
