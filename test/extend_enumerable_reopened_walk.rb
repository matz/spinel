# On a class that extends Enumerable, what a reopened walk of Enumerable answers is kept.
module Enumerable
  def each_entry(*a)
    each(*a) { |x| yield x }
    :custom
  end
  def each_slice(n)
    each { |x| yield [x] }
    self
  end
end
class K
  extend Enumerable
  def self.each; yield 3; yield 1; self; end
end
p K.each_entry { |x| p x }
p K.each_slice(2) { |x| p x }
p K.each_with_index { |x, i| p i }

# its own arguments reach it: optional, rest and keyword ones
module Enumerable
  def each_cons(*r, by: 1)
    each { |x| yield [x, r, by] }
    self
  end
  def reverse_each(n = 1)
    each { |x| yield x * n }
    self
  end
end
p K.each_cons { |x| p x }
p K.each_cons(1, 2, by: 3) { |x| p x }
p K.reverse_each { |x| p x }
p K.reverse_each(4) { |x| p x }
